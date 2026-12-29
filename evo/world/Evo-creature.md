# The life of a creature in Evo

A creature in Evo senses, decides, moves, eats, may have children, and dies. Nothing else happens to it, and nobody gives it points. Whoever finds enough food leaves descendants, and that is all the selection there is. This page follows one grazer from birth to death, with the numbers that rule its life.

## Table of contents

- [From birth to death](#from-birth-to-death)
- [What it senses](#what-it-senses)
- [How it decides](#how-it-decides)
- [What it costs to live](#what-it-costs-to-live)
- [Having a child](#having-a-child)
- [Dying, and walking in](#dying-and-walking-in)
- [Bumping into each other](#bumping-into-each-other)
- [In what order](#in-what-order)

[Evo](Evo) · [Documentation index](Home)

## From birth to death

```mermaid
stateDiagram-v2
    [*] --> Living: a founder, or a child
    Living --> Deciding: ten times per second
    Deciding --> Living: push, turn, call
    Living --> Breeding: 4 units of energy
    Breeding --> Living: gives 2 to a child
    Living --> [*]: caught, starved, or old
```

*Takeaway:* energy decides everything; a child is paid for out of it, and running out of it is death.

A newborn begins with 2 units of energy and does not know that it is a newborn. Its brain gets the same kind of numbers as its parent's. It smells food, heads for it, touches it and gains one unit. A few pieces later it has 4 and splits off a child. If it is unlucky, or slow, it runs out. If it manages well, it dies of old age after 90 seconds.

## What it senses

Ten times per second a creature gets 32 numbers. All are relative to itself: ahead or behind, left or right, near or far.

- **What it is drawn to** (3): the direction and nearness of its *attractor*. For a grazer that is the nearest food it smells, within 18 units, or a camp or piece of wood when it has [work](Evo-settling#from-wood-to-a-camp) to do. In a world where creatures [stay near each other](Evo-family-and-bonds-acts#staying-near) it can be its partner. For a hunter it is the nearest grazer.
- **Itself** (2): its speed and its hunger.
- **What is around it** (24): in each of eight directions how near the nearest creature, the nearest wall or rock, and the nearest hunter is, up to 6 units away.
- **What it hears** (3): the direction and loudness of the loudest [call](Evo-habitats-night#calls).

It does not know where it is, how old it is, or what it did a moment ago. The function that makes these numbers, `sense()` in [senses.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/senses.h), is the same one that describes a teacher during [school](Evo-schools-and-duels-teachers).

## How it decides

Its brain is a small network: the 32 senses feed 12 hidden units, and those feed 3 outputs. The outputs say how hard to push forward, how hard to the left, and how loud to call. That holds until the next decision.

The strengths of all connections, 435 numbers, are the creature's *genome*. This is a *reflex* brain: the same senses always give the same answer. Evo also has [brains that remember](Evo-minds), and in either kind a creature may learn during its life.

Each unit squeezes its sum with `x / (1 + |x|)`. That needs only simple arithmetic, so a brain decides exactly the same on every computer. The usual `tanh` comes from the system's math library and can differ in the last digit.

## What it costs to live

| What | Units of energy |
| --- | --- |
| Being alive | 0.06 per second, half of that in the light of a fire |
| Moving at top speed | 0.10 per second more |
| Calling at full loudness | 0.03 per second more |
| A piece of food | gives 1 |
| A child | costs 2, once the parent has 4 |

The cost of moving grows with the square of the speed, so half speed costs a quarter. A newborn that never eats lasts about 33 seconds if it stands still, and 12 if it runs at full speed. A piece of food is worth about six seconds of running.

No more than 5 units can be stored. An ordinary meadow grows 14 pieces per second, which feeds a limited number of mouths. When it is full, whoever finds food sooner takes it from the others. For creatures of another size all of this [scales with the body](Evo-bodies-and-ecology#what-size-costs).

## Having a child

A creature with 4 units of energy has a child at once. It gives 2 to the child. The child stands beside it, with the same tribe, the same role (grazer or hunter), and its parent's genome with small errors: each number has an 8% chance to change by a random step. Of 435 numbers about 35 change. Most changes do little, some are harmful, and now and then one helps.

A child can do from birth what a grown creature can, unless you ask for [growth](Evo-carcasses-and-growth#a-child-that-grows). The window [draws it small](Evo-window-traces#the-newborn) at first either way.

In a world with [bonds](Evo-family-and-bonds) two grazers can have a child together. Each pays half, and one without a partner [breeds later](Evo-family-and-bonds-parents). They can also [look after each other](Evo-family-and-bonds-acts).

A child inherits the brain its parent was *born* with, not what the parent learned since. What it does get from its parent's experience is the [know-how](Evo-settling#how-know-how-travels) of crafts.

The number of births between a founder and a creature is its *generation*, counted the longest way if it has two parents. An ordinary world holds at most 320 creatures; above that nobody has children until there is room.

## Dying, and walking in

A creature dies when its energy is gone, when it is older than its lifespan, or when a hunter touches it. What it carried falls where it died. You [see its body](Evo-window-traces#the-dead) for a minute. Others can eat from it only in a world with [carcasses](Evo-carcasses-and-growth), such as the launcher's four worlds of one family.

In most worlds a population cannot vanish. When fewer than six grazers are left, a new one walks in each second: a founder again, with a few random changes. In a world with hunters the same holds below two. These *rescues* are counted, so a world that needed none can say so. A world of [one line](Evo-playing#one-line) has no rescue. There the end is the end.

## Bumping into each other

Two creatures cannot stand in the same place. After everyone has moved, those that overlap are pushed apart, each by half, and lose the speed with which they collided. A push can cause another overlap, so this is repeated up to four times per step. Rocks and walls stop a push as they stop a walk.

It matters more than it seems. Without bodies a whole crowd could eat at the same spot, and the option `--no-bodies` shows that world.

## In what order

The world moves in steps, *ticks*, of a sixtieth of a second. In each one:

1. every sixth tick, everyone senses and decides, after a turn of camp work for grazers;
2. everyone moves, eats or hunts, and pays, the oldest first;
3. overlapping bodies are pushed apart;
4. a broken gate opens, children are born, the dead are removed, and once a second grazers [get to know](Evo-family-and-bonds) who is near in a world with bonds, and may share food;
5. food grows, camps burn their wood and fields ripen, [carcasses](Evo-carcasses-and-growth) are eaten and fade, the [ground](Evo-ground) wears and [roads](Evo-roads-and-stores) fade in a world that has them, newcomers walk in, and night falls or ends.

A grazer that is caught early in a tick does nothing more in it, and has no child. The order is part of the rules: change it and every world changes. It is written once, as the list `World::TickPipeline` in [world.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/world.h): seventeen small *systems* with a name each, from DECIDE to TURN NIGHT. What each one does is in [world.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/world.cpp).

What is one of them good for? In debug mode you can [switch it off](Launcher-overlays-debug#switching-systems-off) and see. Without RESCUE, for example, nobody walks in when a tribe is almost gone.
