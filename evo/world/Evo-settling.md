# How Evo's creatures build a village

In a settling world a family of creatures can build a village. Its members carry wood and stone to a shared place, find out how to make fire, and from there work their way up to huts, fields, carts and even mines. Nobody tells them how. Each step has to be discovered by one of them, and what it knows can spread, or be lost when the last one that knew it dies.

## Table of contents

- [From wood to a camp](#from-wood-to-a-camp)
- [Camps, wood and stone](#camps-wood-and-stone)
- [The first fire](#the-first-fire)
- [The ladder of crafts](#the-ladder-of-crafts)
- [How know-how travels](#how-know-how-travels)
- [Diligence](#diligence)
- [What always holds](#what-always-holds)

[Evo](Evo) · [Parent guide](Labs) · [Documentation index](Home)

Subpages: [The crafts](Evo-settling-crafts) · [Roads and stores](Evo-roads-and-stores)

## From wood to a camp

Take a *grazer*, a creature that lives on food from the ground, that has just eaten well. It sees a loose piece of wood, walks to it and picks it up. It sees a second one and takes that too. Now its hands are full. No camp of its tribe is near, so it founds one where it stands and puts the wood down. The next grazer of the tribe that finds wood brings it here.

That is the whole mechanism, and it needs no plan. A creature's brain still steers every step. The settling rules only decide *where it wants to go*: when a grazer has work to do, its sense of "the thing I am drawn to" points at a piece of wood or a camp instead of at food. The same skill that finds food then carries wood home.

Settling is on in every world of the launcher. In the lab's own program you ask for it with `--settle`.

## Camps, wood and stone

Loose pieces appear at random free places, three every two seconds: two of wood, then one of stone. No more than 24 of a kind lie loose at once. A grazer carries two pieces, or six with a cart, and sees pieces up to 6 units away, which is six times its own width.

```mermaid
flowchart TD
    Fed{"Enough energy to work?"} -->|no| Food["Looks for food"]
    Fed -->|yes| Pick["Picks up a piece its tribe wants"]
    Pick --> Full{"Camp of its tribe within 16 units?"}
    Full -->|no| Found["Founds one here, if it fits"]
    Full -->|yes| Lay["Carries it there and lays it down"]
    Lay --> Work["The camp does one piece of work, the fire first"]
```

*Takeaway:* a camp only ever works at the moment something is delivered; without deliveries nothing gets built.

A few rules keep this sensible:

- **A tribe fetches only what it needs.** A camp has room for twelve pieces of wood, and for the stones of its hearth and its next hut. Only [a store](Evo-roads-and-stores#a-store), in a world that has them, holds more. A grazer leaves a piece alone when enough of its kin already carry that kind.
- **Camps keep their distance**, 16 units from every other camp, and the light of their fire must fall inside the world's walls. The first grazer of a tribe may have to carry its load toward the middle of the world before a camp fits.
- **Hunger comes first.** A grazer that gets hungry goes back to looking for food and keeps what it carries. One that dies drops it on the spot.

In the code each grazer gets one turn at this work before every decision (`World::settle()`), and `settle_target()` picks where it walks in between. Both are in [settling.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/settling.cpp).

## The first fire

A fire needs a hearth of three stones, laid once, and three pieces of wood to light. No creature starts out knowing how to do that. A grazer that delivers to a camp with enough in its pile tries it anyway, and one try in twenty catches. A failed try uses up the wood all the same. The creature whose try catches now *knows* fire, and will light the next one without guessing.

A burning fire is worth the trouble. Its light reaches 6 units, and inside it:

- no hunter smells or catches a grazer;
- every creature pays half as much energy for resting.

So a fed grazer that knows fire walks to it when it sees a hunter, if its camp is within 16 units. The fire burns one piece of wood every twelve seconds and goes out when the pile is empty, so a village has to keep fetching.

## The ladder of crafts

Fire is the first of seven *crafts*. A creature can only try the one after the last it knows, so every tribe climbs in the same order.

```mermaid
flowchart LR
    Fire --> Building["Building: huts"] --> Farming["Farming: fields"] --> Wheel["The wheel: carts"] --> Smelting["Smelting: metal"] --> Engine["The engine"] --> Mining
```

*Takeaway:* each craft makes one thing at a camp, and only while that camp's fire burns.

The option `--crafts N` ends the ladder after N of them, which is how the lab measures what a single craft is worth. [The crafts](Evo-settling-crafts) tells what each one costs, does and changes.

## How know-how travels

What a creature knows is not in its genes. It is passed on in three ways:

- **by trying**: a creature finds the next craft at a camp, as with fire;
- **by birth**: a child knows what its parent knows;
- **by watching**: a grazer in the light of a fire of its own tribe learns fire, and every craft that has made something at that camp.

The last way is why a discovery spreads from camp to camp within a tribe, and never to another tribe. A newcomer that walks into the world knows nothing. When the last creature that knew a craft dies, the craft is gone and has to be found again, unless something it made still stands beside a burning fire. This is the only knowledge in Evo that lives in a population and not in its genome.

The *chronicle* lists what happened in order: camps founded and left, crafts found, fires lit and gone out, and everything that was built. A camp is left when the last grazer of its tribe has died.

## Diligence

How much should a grazer work, and when should it stop to eat? Evo does not decide that. Each grazer has a *diligence* between 0 and 1. It works while it holds at least `4 × (1 − diligence)` units of energy, where 4 is what it needs to have a child. At 0 it never works, at 1 it works however hungry it is.

Founders start at 0.675, which means they work above 1.3 units. A child gets its parent's diligence, changed by a small random step with a standard deviation of 0.05. From there on, evolution chooses: a line that works too much or too little for its own good has fewer children. The options `--diligence` and `--drift` change both numbers.

It turns out that work pays the tribe and not the worker, so diligence falls over the generations. The [findings](Evo-findings) hold the measurements.

## What always holds

- **A camp spends only what its fire can miss.** Everything after fire is made while the fire burns and from the wood above half a full pile. The program refuses settings in which the most expensive craft would not fit above that half.
- **A camp's light stays inside the outer walls.** Rocks and inner walls may stand in it, and it shines past them. Everything a camp builds stands on a site clear of rocks and walls, and a camp without a free site builds no more.
- **Creatures never forget** while they live, and hunters know and carry nothing.
- **Chances have their own random stream.** Whether a try catches, and the step in a child's diligence, are drawn apart from where things appear, so changing a chance moves no piece of wood.
- **A camp works only at a delivery.** A camp with full piles and a fire that needs nothing would never work again. A burning fire prevents that; a test that switches burning off has to mind it.

To add a craft, see [Changing Evo](Evo-changing#a-new-craft).
