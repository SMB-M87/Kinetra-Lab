# The crafts a tribe in Evo can learn

Once a tribe has fire it can learn six more crafts, one after the other. Each one makes something at the camp: a shelter, a field, a cart, and later metal and machines. This page tells what each costs, what it gives, and how one leads to the next.

## Table of contents

- [What each craft costs](#what-each-craft-costs)
- [Huts](#huts)
- [Fields](#fields)
- [Carts](#carts)
- [Industry](#industry)
- [What limits them](#what-limits-them)

[Settling](Evo-settling) · [Evo](Evo) · [Documentation index](Home)

## What each craft costs

| Craft | Makes | Wood | Stone | Metal | Per camp |
| --- | --- | --- | --- | --- | --- |
| Fire | A fire | 3 | 3, once | | 1 |
| Building | A hut | 4 | 2 | | 3 |
| Farming | A field | 4 | | | 1 |
| The wheel | A cart | 4 | | | 2 |
| Smelting | A kiln | 2 | 4 | | 1 |
| The engine | An engine | 2 | | 2 | 1 |
| Mining | A mine | 2 | | 2 | 1 |

A creature that knows a craft simply makes the thing when the camp wants one and has the material. One that knows only the craft before it *tries*: the material is used up either way, and 15 tries in 100 catch. A try that catches makes the thing and teaches the creature the craft.

The fire always comes first. A camp does one piece of work at each delivery, and the first six pieces of wood in its pile are never spent on anything but the fire. A pile holds twelve, so a craft has at most six pieces of wood to work with.

## Huts

A hut keeps hunters away without a fire. Within 1.5 units of it no hunter smells or catches a grazer. It gives no warmth, so resting there costs the usual energy.

A fed grazer that knows building and sees a hunter runs to the nearest hut of its camp, unless it also knows fire and the camp's fire burns. Then it goes to the fire, because a fire shelters the whole camp and a hut only its doorstep. That also means a hut matters mostly while the fire is out.

In a world with [stores](Evo-roads-and-stores#a-store) a camp has two huts, and a store takes the place of the third.

## Fields

A field turns a grazer's energy into more food than it cost. A fed grazer that knows farming and has nothing to fetch walks to its camp's field and sows: two seeds for half a unit of energy. Each seed becomes a piece of food worth one unit. So half a unit becomes two, for whichever grazer comes to eat it.

One seed ripens every three seconds. A field holds at most six seeds, and ripening waits while eight pieces of food lie there uneaten.

## Carts

On foot a grazer carries two pieces and only goes for what it sees, up to 6 units away. With a cart it carries six, and goes out for anything within 18 units, as far as it smells food.

A cart waits at its camp. A grazer that knows the wheel and stands there with empty hands takes one when there is something worth fetching in reach, and leaves it when it comes back and nothing is left to fetch. If the creature pulling it dies, the cart falls apart into its four pieces of wood. A tribe keeps two carts for each of its camps, counting those that are out.

## Industry

The last three crafts feed each other.

```mermaid
flowchart LR
    Pile["Wood and stone"] --> Kiln
    Kiln -->|metal| Engine
    Kiln -->|smoke| Air["No wild food within 8 units"]
    Engine -->|sows| Field
    Kiln -->|metal opens| Mine
    Mine -->|stone| Kiln
```

*Takeaway:* industry moves food from the meadow, where smoke kills it, to the field, where an engine sows it.

**The kiln** makes metal. While the camp's fire burns it turns one stone and one piece of wood into a piece of metal every six seconds, until the camp holds four. That gives stone a use after the hearth and the huts. While it works it smokes: within 8 units no wild food grows, though a field's food still ripens. A camp with a full store of metal has clean air again.

**The engine** stands by the field and sows it without a grazer: two seeds every three seconds while there is room, and seeds ripen twice as fast. A camp without a field has no use for one. Every four sowings wear out a piece of metal. A sowing round of four takes twelve seconds and a piece of metal six, so a busy engine keeps its kiln at work, and smoking, half of the time.

**The mine** supplies stone for the kiln. A fed grazer that knows mining walks there when its tribe needs stone and pays 0.08 units of energy for each piece. The mine gives at most one piece every three seconds and holds 24; then it is empty and its entrance dims.

## What limits them

- **A camp among rocks can run out of sites.** Huts stand on one of six places, 4 units from the camp's center, and the other buildings need free sites too, a store included. A camp without one goes without, so a tribe with only such a camp never smelts.
- **Kilns come after carts.** No camp saves stone for a kiln until a cart has been made there. Until its first cart a world is therefore the same with and without the later crafts, which is what makes a comparison with `--crafts 4` fair.
- **Smoke kills food after its place was drawn.** The rest of the food grows exactly where it would have without the kiln.
- **Metal is accounted for:** what the kilns made equals what camps hold, what was built from it and what the engines wore out.
- **Huts and carts show little in a census.** A fire already shelters the whole camp, and loose material is not scarce. Industry feeds no more grazers than a census can tell. The [findings](Evo-findings) hold the numbers.

All of these numbers are fields of `WorldSettings` in [world.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/world.h); `World::use_camp()` in [settling.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/settling.cpp) decides which piece of work comes next.
