# Evo: settling

A settling world in full: how a camp is founded, what each craft costs and does, industry and mining, and diligence, a trait that evolves. [Evo's guide](Evo#settling-camps-fire-and-the-crafts) has the ladder of crafts, fire and know-how.

## Table of contents

- [Concepts](#concepts)
- [Camps, wood and stone](#camps-wood-and-stone)
- [The crafts after fire](#the-crafts-after-fire)
- [Industry](#industry)
- [Diligence](#diligence)
- [Invariants](#invariants)
- [Changing settling](#changing-settling)

[Evo](Evo) · [Parent guide](Labs) · [Documentation index](Home)

## Concepts

| Term | Meaning |
| --- | --- |
| Material | Wood and stone: loose pieces that appear in a settling world (`--settle`). A creature carries two at most, and six with a cart |
| Hut, field, cart | What the crafts after fire make at a camp. A hut is shelter from hunters without a fire. A field turns the energy of a sower into food beside the camp. With a cart a grazer carries six pieces and fetches from as far as it smells food |
| Kiln, metal, smoke, engine | What smelting and the engine make. A kiln makes metal from stone and wood while its camp's fire burns, and while it works it smokes: within 8 units of it no food grows, except on a field. An engine is made of metal, sows its camp's field without a grazer and brings its seeds on twice as fast, and wears metal out |
| Chronicle | What happened in a settling world, in order: camps founded and left, crafts found, fires lit and gone out, huts raised, fields laid out, kilns built and engines made; in a world with nights, each nightfall with or without a fire of the tribe, and a line the night took ([night and day](Evo-habitats#night-and-day)) |

## Camps, wood and stone

```mermaid
flowchart TD
    Learn["In the light of a fire of its tribe: learns fire and what that camp made"] --> Can{"Works? energy at least breed energy x (1 - diligence)"}
    Can -->|no| Food[Its brain looks for food]
    Can -->|yes| Pick["Hands not full: mines stone, or picks up a piece its tribe wants"]
    Pick --> Found["Full hands, no camp of its tribe within home range: founds one, if it fits"]
    Found --> Sow["On its camp's field, knowing farming: sows"]
    Sow --> Empty{Empty hands?}
    Empty -->|yes, in its camp| Cart[Takes a cart out, or leaves one]
    Empty -->|no| Lay["In the camp it carries to: lays down what that camp takes"]
    Lay --> Work["Laid something: use_camp(), one piece of work, the fire first"]
```

*Takeaway:* a grazer's camp work is one turn at each decision (`World::settle()` in [settling.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/settling.cpp)), before any creature senses, and a camp only ever works at a delivery; where the grazer walks in between is `settle_target()`'s choice.

**Settling: camps, wood, stone and fire.** With `--settle`, loose pieces appear at random free points, three every two seconds: two of wood and then one of stone, and no more of a kind than 24 lying loose. A grazer works while it holds enough energy, which its diligence sets (below); for a founder that is 1.3 units. It walks to a piece it sees, which is as far as its neighbor senses reach, 6 units, and picks it up, if the camps of its tribe have room for more of that kind than its grazers already carry. A camp has room for wood until its pile holds twelve pieces, and for the stones of its hearth and of its next hut. With two pieces, or with one and no other wanted piece in sight, a grazer carries them to the nearest camp of its tribe that takes a kind it carries. There it lays down what the camp has room for and carries the rest on to a camp that has room; what no camp of its tribe has room for it lays down all the same. If no camp of its tribe lies within 16 units, it founds one where it stands, provided a camp fits there: the light of its fire inside the outer walls, clear of rocks and inner walls, and 16 units from every other camp. The first of a tribe carries full hands toward the middle of the world until one fits. A grazer that gets hungry goes back to food and keeps what it carries; one that dies drops it where it died.

## The crafts after fire

**The crafts after fire: huts, fields and carts.** `--crafts N` ends [the ladder](Evo#settling-camps-fire-and-the-crafts) after N of them. Settling uses all seven by default. A camp works at the later crafts only while its fire burns, with one piece of work for each delivery, the fire first, and only with the wood beyond half a full pile, six pieces, which stay for the fire. A creature that knows a craft makes its thing when the camp wants one and holds the material. A creature that knows the craft before it tries: the try uses the material all the same and catches with a chance of 0.15. A try that catches makes the thing, and the creature that made it now knows the craft.

- **Building** takes four pieces of wood and two stones and raises a hut on one of six sites, 4 units from the camp's center; a camp holds three. Within 1.5 units of a hut no hunter smells or catches a grazer, with or without a fire. A hut gives no warmth. A fed grazer that knows building and sees a hunter heads for the nearest hut of its camp, unless it knows fire and the camp's fire burns: then it goes to the fire.
- **Farming** takes four pieces of wood and lays out a field, one for each camp: a round of 2 units on a free site. A fed grazer that knows farming, with nothing to fetch or carry, walks to the field of its camp and sows: two seeds for half a unit of energy, while the field holds six seeds at most. One seed ripens into a piece of food on the field every three seconds, and waits while eight pieces lie there. A sowing so turns half a unit of energy into two, for any grazer that comes to eat it.
- **The wheel** takes four pieces of wood and makes a cart, which waits at its camp. A tribe keeps two carts for each of its camps, waiting or out. A grazer that knows the wheel and stands in its camp with empty hands takes a cart when a piece its tribe wants lies within the reach it smells food from, 18 units. With a cart it carries six pieces and goes out for what lies within that reach; on foot it fetches only what it sees. Back in the camp with empty hands and nothing left to fetch, it leaves the cart there. A cart whose puller dies falls apart into its four pieces of wood.

## Industry

**Industry: a kiln and an engine.** Smelting and the engine are tried and learned like the earlier crafts, by the camp's fire and from the wood beyond the fire's reserve.

- **Smelting** takes two pieces of wood and four stones and builds a kiln on a free site, one for each camp. A camp keeps a kiln's stones only once a cart was made there, so a world is the same with and without smelting and the engine until its first cart. While the camp's fire burns, the kiln makes a piece of metal every six seconds of work, from one stone and one piece of wood beyond the reserve, until the camp holds four pieces; a camp with a kiln keeps two stones for it. That gives stone a use after the hearth and the huts.
- **Smoke.** A kiln that works smokes. Within 8 units of it no food grows: a piece whose place falls there is lost. A field's food is tended and ripens all the same. The smoke is there only while the kiln works, so a camp with a full store of metal has clean air.
- **The engine** takes two pieces of metal and two of wood and stands by the camp's field, one for each camp; a camp without a field has no use for one. It runs while the fire burns and the camp holds metal. Then it sows the field without a grazer, two seeds every three seconds while the field has room, and a seed ripens in half the time, one every second and a half. Every four of its sowings wear out a piece of metal, so a running engine keeps its kiln at work for half of the time, and smoking.

**Mining.** After an engine is built, a camp can discover mining and open a mine on a free site for two wood and two metal, and keeps no piece back for the engine: the mine's stone feeds the kiln that makes more. A fed grazer that knows mining walks to a mine of its tribe when the tribe needs stone. Each piece costs the worker 0.08 energy and goes into its usual load. The mine yields at most once every three simulated seconds, and its entrance dims when its 24 pieces run out. The census counts opened mines and mined stones. Use `--crafts 6` to compare with the industry that ends at the engine.

## Diligence

**Diligence, a trait that evolves.** How much a grazer works is its diligence, a number from 0 to 1: it works while it holds at least `4 × (1 − diligence)` units of energy, where 4 is the energy at which it has a child. At 0 it never works, at 1 it works however hungry. A founder has 0.675, which makes the 1.3 units from above (`--diligence X` gives another). A child has its parent's diligence, changed by a random step with a standard deviation of 0.05 and kept between 0 and 1 (`--drift X`; with 0 no line ever differs). A founder that walks in later has the founders' diligence. Nothing else chooses it: a line that works more or less than is good for it has fewer children, or more. The window shows the mean of the living grazers, and the program prints it with the lowest and the highest at the end.

*Measured:* fire is what pays against hunters, fields feed more grazers, industry moves food from the meadow to the fields, and diligence falls because work pays the tribe and not the worker ([crafts](Evo-findings-crafts#the-crafts), [industry](Evo-findings-crafts#industry), [diligence](Evo-findings-crafts#diligence)).

## Invariants

- **Settling changes nothing without it.** A run without `--settle` takes no draw for it and decides nothing by it, so the recorded fingerprints stand. With it, loose pieces and the food of a field take their places from the placement stream, and whether a try catches is drawn from a stream of its own, so a change of a chance moves no piece. A child's step in diligence has a stream of its own too.
- **A camp's light stays inside the outer walls**, and camps keep their spacing; rocks and inner walls may stand in a light, and it shines past them. Huts and fields stand on sites inside the light, clear of rocks and walls, and a camp with no free site builds no more.
- **A camp spends on huts, fields, carts, kilns, metal and engines only what its fire can miss**: it makes them while its fire burns, and its pile keeps half its limit through every such piece of work. The settings are refused when the dearest of them would not fit above that half.
- **A world is the same with and without smelting and the engine until its first cart is made**: until then no camp keeps a stone for a kiln. The ladder up to the wheel (`--crafts 4`) is the world recorded before industry, with its fingerprints.
- **Smoke takes no draw from a stream.** A piece of food whose place lies in smoke is lost after its place was drawn, so the food that does grow lies where it would have without the kiln.
- **Metal is only made, held and used**: what the kilns smelted is what the camps hold, what the engines took to be made, and one piece for every four sowings of an engine.
- **Know-how only grows in a life.** A creature never forgets; knowledge ends with the last that had it. A hunter knows nothing and carries nothing.
- **With a drift of zero, every grazer has the founders' diligence** and the world takes no step for it: the worlds recorded before lines differed stand, with their fingerprints. With drift, a diligence stays within 0 and 1, and a creature keeps the one it was born with.

## Changing settling

- **A new craft** is a bit in `Craft` and a place in `ladder` in `settling.h`, with `craft_count` raised; what it takes and gives as fields of `WorldSettings`, with their checks in `World`'s constructor; when a camp wants one in `World::wants()`, its cost in `cost_of()` and what it makes in `raise()`, all in `settling.cpp`; a count in `Tally` and `Census`; its name in `main.cpp`, in the window's lines and in `craft_names` (`observatory.cpp`); its find in the chronicle (`EventKind`) and its icon on the census panel's ladder (`craft_icons` in `presentation.cpp`, card `evo.hud.crafts`); and a card for what it builds under [Camps and crafts](Evo-docs-cards#camps-and-crafts), such as `evo.camp.kiln`, since `kinetra_evo_explain_tests` fails while something on screen has no card. Know-how is a bit per craft in an 8-bit `know_how`: seven are taken and one is free, and a wider one changes the stored world's format (`world_state.cpp`). If it takes a material in a new way, say so in `takes()` and `demand_of()`, or nobody brings it. Give it an effect that a census can show, and measure it across seeds against the ladder that ends before it (`--crafts`).
- **A new custom**, a behavior that settling learns: know-how that changes what a grazer does rather than what a camp makes, as knowing fire sends a grazer to the fire when a hunter shows and knowing the wheel lets it take a cart. Know-how is `Creature::know_how`, a bit per `Craft` ([settling.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/settling.h)), and it travels three ways, which a custom follows: taught to a child in `breed_and_die()`, found by trying in `tend_fire()` or `use_camp()` with a chance from a stream of its own, and seen in a fire's light in `settle()`, from the crafts that made something at that camp (`Camp::shows`). If it is found at a camp by trying, it is a craft: follow *A new craft* above, and let its effect be a choice in `settle_target()` or `settle()` guarded by `knows()`. If it is found another way, it still needs a bit: seven are taken and one is free, and a wider `know_how` changes the stored world's format (`world_state.cpp`). Add it to the chronicle (`EventKind`), to `Census::knowing`, to the census panel's icons of the ladder (`craft_icons` in `presentation.cpp`, card `evo.hud.crafts`), and to the cards that name it. It is in no gene and no code, so a creature code never carries it; say so in [Concepts](#concepts).
