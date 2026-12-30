# From order to product in i4sim

The movers in i4sim do not drive around for fun. Each trip serves a product that has to visit a number of stations in a fixed order. This page follows such a product from the moment it is ordered, and explains how the factory chooses the station and the mover for it.

## Table of contents

- [What is made](#what-is-made)
- [A product's life](#a-products-life)
- [Choosing a station](#choosing-a-station)
- [Choosing a mover](#choosing-a-mover)
- [All orders at once](#all-orders-at-once)
- [At the station](#at-the-station)
- [What a mover is doing](#what-a-mover-is-doing)

[i4sim](I4sim) · [Documentation index](Home)

## What is made

The factory makes two kinds of product. A *trimmer* needs four steps, a *personalized trimmer* six. The list of steps is its *recipe*. Each step takes five seconds at a station that can do it, and in the code a station is a *producer*.

While the workload is on, new products are ordered at random, with the run's seed, as long as there are fewer open products than movers. So there is always work, but never more than the fleet can carry. At most one product is ordered per 0.005 seconds, one per tick at the default step.

## A product's life

```mermaid
stateDiagram-v2
    [*] --> waiting: ordered
    waiting --> transporting: station and mover found
    transporting --> queued: its mover arrived
    queued --> processing: first in the queue
    processing --> processing: next step, same station
    processing --> waiting: next step elsewhere
    queued --> waiting: station stopped
    transporting --> waiting: station stopped
    processing --> completed: recipe done
    completed --> [*]
```

*Takeaway:* a product goes around this circle once for every station it needs, and it keeps the same mover the whole time.

That last part is a choice with consequences. A mover is not a taxi that drops its passenger at a station. It stays with the product until the recipe is done, also while the product is being worked on or waits in a queue. So a full station keeps movers busy too.

## Choosing a station

Often several stations can do the next step. The factory takes the cheapest, and weighs two things for it: how long the queue is, and how far away it is. A nearby station with a long queue can lose to a quiet one across the hall.

A queue has a limited number of places. The product reserves its place before the mover leaves, so nobody arrives at a full queue.

If all suitable stations are full or stopped, the product waits. It would be a waste to search again every tick with the same outcome, so the factory searches again only when something has changed: a place came free, or a station was started. The product is then planned in the next tick.

A run whose floor was changed underway is stricter, because a station may be cut off: there a product [takes only a station in reach](I4sim-floor-change-orders#only-stations-in-reach), and a place only with a mover.

## Choosing a mover

The nearest free mover gets the job, provided it can leave. That proviso matters: a mover that is closest, but parked behind three others, is no use. The movers are tried from near to far, and the first one with a clear way out wins. Of two at the same distance the first in the list goes.

A mover that is shut in by its parked neighbors counts as one mover length further away. The one on the outside then leaves first, and that opens the way for the one behind it. [Parking and leaving](I4sim-parking) tells more about it.

## All orders at once

Two orders come in. Each takes the mover nearest to its station, one after the other, and the two movers drive past each other to opposite ends of the hall. Swapping them would have saved both a long way.

The setting `assignment` with the value `together` prevents that. It is off by default and can be turned on in an [experiment](I4sim-planning#the-switches) only. All open orders and all free movers are then divided at once, so that the ways they drive are shortest *in total*. The arithmetic is Kinetra's [`min_cost_assignment`](https://github.com/SMB-M87/Kinetra/wiki/Engine-simulation-fleet#who-takes-which-job).

- **A division is not final.** As long as a mover has not left its parking place for an order, it can be given another one. A mover that is under way keeps its order.
- **It is made again** when an order or a free mover comes in and when you rush an order. While both an order and a mover are left over, it is tried again every 0.15 seconds.
- **With too few movers** rushed orders go first, and then the oldest, as far as a mover can reach them. The shortest total counts only among the orders that are served, so a nearby new order never pushes out an old one.
- **The way counts, not the straight line.** A mover that is shut in counts as one mover length further away, as above.

It finishes more products on most floors, but not on all, and on the largest floor movers wait a little longer ([what it gives](I4sim-planning#what-it-gives-so-far)). On a packed floor where many movers are hemmed in it can be slow.

## At the station

A station has one *processing place*, a square in front of it, and only the first product in the queue may use it. The movers of the others wait. When the first is done and leaves, the next one drives up.

If the next step of the recipe can be done at the same station, the product stays where it is. It keeps the reservation, so nobody pushes in between.

You can interfere with this:

- **A stopped station** pauses its work and takes nothing new. Products that were on their way to it or stood in its queue look for another station.
- **A broken mover** keeps its product. After the repair both go on where they were.
- **A rushed product** goes to the front of the queue, but not ahead of the product being worked on.

[Breaking things on purpose](I4sim-disruptions) describes what that does to the whole factory.

## What a mover is doing

A mover is in one of three states:

```mermaid
stateDiagram-v2
    [*] --> idle
    idle --> moving: goal with a route
    idle --> unreachable: goal without a route
    moving --> idle: arrived
    moving --> unreachable: no route anymore
    moving --> moving: new goal
    unreachable --> moving: new goal with a route
```

*Takeaway:* a mover without a route is not idle; it has a goal that it cannot reach at the moment.

An unreachable mover stands still and has no speed. When a way opens, or it gets a goal it can reach, it leaves from rest, within its normal acceleration. If it drove on at the speed it once had, it could not brake in time for a mover standing right beside it. A mover that loses its route and finds another before the next tick has not stood still, so it keeps its speed.

Apart from that the simulation remembers *who* gave a mover its goal (`Mover::goal_source`), because that decides what may happen to it:

- `automatic`: production or parking chose it. Production may give it another one.
- `manual`: you sent it there, or a showcase scene did. It keeps that goal until it arrives, and gets no work in the meantime.
- `parking_staging`: it wants to park, but waits a moment, to leave the way free for another.
- `making_way`: it has left its parking place for a moment to let another pass, and will go back.

That a mover is broken stands apart from both. A broken mover keeps its state, its goal and its product.

Only one part of the code, `Goals`, gives a mover a new goal. It also cancels everything that depended on the old one, such as an agreement about passing. If you set a destination anywhere else, you leave such an agreement behind. In the same way a queue changes only through `Production::enqueue()` and `dequeue()`, which let waiting products know that something has changed. Both are in [simulation/detail](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/i4sim/include/i4sim/simulation/detail).
