# Why Evo's camps, crafts and river work this way

When Evo's creatures began to build, one question came first: should the brain learn it? The answer was no. Building is a fixed job, the brain only walks, and knowledge passes from creature to creature at the fire. This page gives the reasons for that, for the order and prices of the crafts, and for the map with a river through it.

## Table of contents

- [Fixed jobs, shared knowledge](#fixed-jobs-shared-knowledge)
- [A ladder of crafts](#a-ladder-of-crafts)
- [Who works, and what it pays](#who-works-and-what-it-pays)
- [The river](#the-river)
- [Learning the way across](#learning-the-way-across)
- [When a line has learned the ford](#when-a-line-has-learned-the-ford)

[Evo: decisions](Evo-decisions) · [Documentation index](Home)

Subpages: [Roads and stores](Evo-decisions-settling-roads)

The longer reasons for the camps and crafts are in the [decision log](History-evo-decision-log); those for the river are only here. How it works is in [settling](Evo-settling) and [habitats](Evo-habitats).

## Fixed jobs, shared knowledge

A fed grazer takes a job: fetch wood, carry it to the camp, build. To the brain, the piece of wood is simply its goal, just as food is. That needs no new sense, no new output and no new lesson, so every brain and every code ever shared can settle.

**Know-how is taught and seen, not inherited.** A creature finds fire by trying, shows it at the fire and hands it to its children. You can watch such knowledge spread, and it can be lost. A gene for fire would only spread as fast as births do.

**A failed try costs as much wood as a success.** When it cost one piece, the piles filled up, nobody delivered or tried any more, and some worlds never found fire. A try that empties the pile keeps the camp asking for wood.

**Camps are 16 units apart and belong to a tribe.** Several camps keep each walk short and show where a tribe lives. When the last of a tribe dies, its camps go too.

## A ladder of crafts

A creature only tries the craft after the last one it knows. A run then tells a story in order, and `--crafts N` can end it early, which is how the worth of each craft was [measured](Evo-findings-crafts).

- **Later crafts succeed three times as often per try** as fire, 0.15 against 0.05, because each try costs four pieces of wood and a camp has few to spare.
- **Huts, fields and carts need a burning fire, and only use wood beyond half a pile.** Without that reserve, tries emptied the pile, the fire went out and the knowledge went with it.
- **A fire keeps hunters off in its light and halves the cost of resting.** A hut keeps them off without a fire, but does not warm. So each has an effect of its own.
- **A kiln's stones are only wanted after a cart was made.** Asking for four stones from the start changed every world from its first hearth on.
- **Smoke stops food from growing; it does not hurt creatures.** Industry should cost something, and lost food shows in a census without any new sense. A full store of metal clears the air.
- **An engine sows a field and also ripens it twice as fast.** An engine that only sowed saved work where work was not scarce, and its smoke made it a loss.
- **A camp opens a mine as soon as it has the two pieces of metal it costs.** It keeps none back for its engine. When it did, camps seldom reached three, and most seeds saw no mine within half an hour.

`--settle` and `--tools` exclude each other for now: both would need the same pair of hands.

## Who works, and what it pays

*Diligence* is the amount of energy from which a grazer starts to work. It is a trait of the line that evolves by default, so that evolution can show whether work pays. The price is known: lines [grow lazier](Evo-findings-crafts#diligence), and a meadow with hunters then holds fewer grazers. `--drift 0` keeps it fixed. A child's step is drawn from a stream of its own, so a run with and one without drift differ in this trait alone.

Three rules about carrying came from watching them go wrong:

- **A grazer sees wood and stone only as far as it sees neighbors.** At the distance it smells food, every fed grazer within 18 units walked to the same piece.
- **It delivers to the nearest camp that still takes what it carries, and fetches only what its tribe has room for.** Delivering to the nearest camp alone let fires farther away go out.
- **Carts belong to a camp, two at most.** When every grazer that knew the wheel kept a cart, they took all the spare wood.

A field pays its tribe only by where it lies. Any creature may eat from it, but the tribe that sowed is the nearest.

## The river

The river map asks one question: does a family learn the way to the other side? A river runs from top to bottom through a meadow of 64 by 40, with a narrow ford above, two bodies wide, and a wide one below, five bodies wide.

**The river is a wall with two gaps.** Creatures already sense walls in the maze and pass the gap of the rift, so a ford needs no new sense and no new way of moving. A design with slow shallows would have needed a rule for wading, and one with a diagonal river only gave a smaller far bank. The user chose the straight river from three sketches; it also matches the picture the [redesign](Evo-redesign) has of minute ten.

**It has no school of its own.** Its creatures come from the meadow's school, so the four stored schools stay as they are. In the code, `habitats` lists the four with a school and `all_habitats` all of them.

**Stone is only across, wood only on this side.** The world starts with three stones beside the founder, just enough for a hearth. Fire can therefore come before the first night, while huts and everything after them need the river. The stones lie beside the founder and not at a fixed place, because that is where its camp will be. The field of stone lies in line with the narrow ford, so the shortest way is the harder one to find.

**Every camp lies on the near bank.** Without that rule some seeds founded a camp across, and its trips crossed no water at all.

## Learning the way across

The knowledge is called ACROSS. A grazer that brings stone from the far bank to a camp learns it and shows it there. The camp remembers the ford of its fastest trip, and others pick it up at the fire. It spreads like a craft because that is how Evo passes things on: brains do not change their route in a few generations.

It is not a craft, though, since nobody builds or carries it. In the code it is a bit beside the crafts (`across_know_how`). On the ladder it is the sixth rung, after FIELD, and only where a river lies.

**A hungry grazer eats first.** A trip takes 15 to 25 seconds, and without a bar grazers starved on the far bank and [whole lines died](Evo-findings-river#hunger-before-the-way-across). One that knows ACROSS and has empty hands therefore needs a share of the energy that a child costs its body:

| Where it is | Share it needs |
| --- | ---: |
| In the camp whose ford it uses | 0.8 |
| On the way from that camp over the ford, or on the far bank | 0.48 |

- **Both bars lie below the price of a child.** A fed grazer has its child first and drops to half that energy. With a bar at the full price [nobody ever set out](Evo-findings-river#a-bar-that-nobody-reached).
- **On the way the bar is lower**, or a grazer would turn round after a few steps. One that comes by without having left the camp may join too; most trips to the ford begin like that.
- **Away from the way the ford does not pull.** Sending everyone home first gave the straightest trips, but cost grazers and lines.
- **It keeps to one ford**: that of the camp whose way it is nearest to, and not that of the nearest camp, which changes as it walks. One that already stands in a ford crosses there.
- **Lazy grazers turn back earlier**, as with [all work](Evo-settling).
- **With stone in its hands no bar holds**, since it walks toward its camp and its food.

The two shares are in [wayfaring.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/wayfaring.cpp).

## When a line has learned the ford

A *trip* runs from leaving the camp with empty hands, or from birth, to the first stone picked up across. Starting it at the camp is simpler than at the edge of the grazer's range, and adds the same walk to every trip.

Its *directness* is the shortest possible walk through either ford divided by the walk it made, so 1 is perfect. The shortest walk is found by trying 17 points across each ford, which always stays at or below the walked length.

A line has learned the ford when its latest generation is at least one and a half times as direct as its earliest and mostly takes the narrow ford. The claim needs at least 8 of 10 seeds. It is always read beside a control run in which nobody can learn the way (`--no-across`); without that control the claim would be true by construction.

Trips can also be split at the moment a line's camp first knows a ford. Those after it are compared with the control's on the same seed, and not with the line's own trips before it. There are only about two of those per seed, made by the lucky ones who arrived, so they already look direct.

By that rule [no line has learned it yet](Evo-findings-river), so the picture that would show "then and now" waits until the numbers support it.

Two rules keep the bookkeeping small. Only the first 8 trips of each generation keep their path, one point every half second and 240 at most. A saved world stores the trips that are under way, without their path or the moment they set out for the ford, and each camp's ford; finished trips are not stored.
