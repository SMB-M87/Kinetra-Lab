# What Evo's dead leave behind, and how its children grow

In the plainest world of Evo a dead creature feeds nobody, and a child can do from birth what its parent can. Two options change that: the dead lie for a minute as food for others, and a child starts small and has to grow. The launcher's four worlds of one family have the first and not the second; its OPEN WORLD has neither. This page tells what a body holds, who may eat from it, and what being young costs.

## Table of contents

- [Asking for them](#asking-for-them)
- [What a carcass holds](#what-a-carcass-holds)
- [Who eats from it](#who-eats-from-it)
- [What returns to the ground](#what-returns-to-the-ground)
- [A child that grows](#a-child-that-grows)
- [What always holds](#what-always-holds)

[The life of a creature](Evo-creature) · [Evo](Evo) · [Documentation index](Home)

## Asking for them

| World | Carcasses | Growth |
| --- | --- | --- |
| The launcher's ONE LINE, MAZE, RIFT and RIVER, and `--one-founder --habitat regions` in the lab's own program | on | off |
| Every other new world | off | off |
| The launcher's OPEN WORLD, also when you send a creature there | off | off |
| A stored world of your own | as its file says | as its file says |

`--carcasses` and `--growth`, each with `on` or `off`, choose for yourself:

```sh
kinetra_evo --graduates --settle --one-founder --habitat regions --carcasses off
kinetra_evo --graduates --settle --habitat open --ground on --carcasses on --growth on
```

**Which to switch on:** begin with carcasses alone. Use both together only with [a ground that wears](Evo-ground). Do not use growth alone, because it costs families their lives ([what was measured](Evo-findings-carcasses)). Why the rules are as they are is with the [decisions](Evo-decisions-world-carcasses).

**The window looks the same either way.** It [shows the dead and draws children small](Evo-window-traces) in every world, also where a body is no food and a child is as able as an adult. For numbers, let an [observed run](Evo-reference-observed-layers#the-carcasses) write down what the dead leave.

## What a carcass holds

Say an ordinary grazer starves. Its energy is gone, but its body is still worth something: 0.6 units, as much as a hunter gets for catching one. That is its *flesh*. A grazer that dies of old age with 3 units left leaves those as well, 3.6 in all.

So a carcass holds the flesh and whatever energy the creature still had. Flesh grows with the body's mass, and a child has less of it: at half its size, a quarter. When a hunter catches something it first takes its usual share, as far as it has room. Only the rest stays behind.

Every creature that starves, grows old or is caught leaves a carcass where it died. A hunter of the night that leaves at dawn does not.

## Who eats from it

```mermaid
flowchart LR
    Death["A death"] -->|"flesh and energy left"| Carcass
    Carcass -->|"one meal a second"| Hunter["A hunter with room"]
    Carcass -->|"one meal a second"| Grazer["A hungry grazer"]
    Carcass -->|"an equal part each second"| Ground["The ground"]
```

*Takeaway:* what the living do not eat within a minute goes back to the ground.

Once a second a creature that touches a carcass may take one meal from it, at most the 1 unit that a piece of food gives. Touching two carcasses gives no second meal.

- **A hunter** eats as long as it has room.
- **A grazer** eats only when it is hungry: below 2 units, for an ordinary body. It does not mind whose body it is, so it also eats from its own dead.
- **A hunter of the night** does not eat from carcasses.

Creatures cannot smell a carcass. They find one by walking into it, and it does not count as food they have `eaten`.

## What returns to the ground

A carcass lies for 60 seconds. Each second it gives up an equal part of what is left, so that nothing remains at the end. A body that was eaten empty still lies until its minute is over.

In a world with a [ground that wears](Evo-ground), each part makes the cell under the body richer. One unit of energy gives back what eating one wild piece of food takes away. That also happens with `--ground watch`, where nobody feels it. Without a ground this energy is simply gone.

## A child that grows

With `--growth on` a child is born at half its size and grows evenly during the first fifth of its life. For an ordinary body that takes 18 seconds. A small kind of body lives shorter and is grown sooner.

| | Newborn | Grown |
| --- | ---: | ---: |
| Size | 0.5 | 1 |
| Speed and acceleration | 0.7 | 1 |
| Energy it can store | 2.5 | 5 |
| Flesh | 0.15 | 0.6 |

The numbers are for an ordinary body. A small body also touches and senses less far. In return a hunter has to come closer to catch it.

**Youth has a price.** The cost of living and the length of life follow the genes, not the size of the moment. A child therefore burns as much as an adult, but runs slower and can save less. The parent still pays 2 units for it. And because a child needs 4 units to breed, it cannot do so before it has grown to 80% of its size.

Founders, and newcomers that walk in, are grown. A child that grows beside a wall is moved away from it. Where there is no room it stays in the middle.

## What always holds

- **Off changes nothing.** A world without the options draws no number for them and writes the same file as ever.
- **The energy adds up.** What the dead left equals what hunters ate, what grazers ate, what returned and what still lies there. A stored world that breaks this is refused.
- **A stored world can gain either option, not lose it.** If it gains growth, creatures born there that are still young become small, by their age.
- **`--ecology flow` refuses both.** Its dead go back to [a soil of its own](Evo-bodies-and-ecology-plants). Schools, exams and tournaments do not take the options either.
- **Fading cannot be switched off** in the [debug menu](Evo-reference-control#switching-a-system-off), or bodies would lie there forever.

The numbers are fields of `CarcassSettings` in [carcass.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/carcass.h) and `GrowthSettings` in [genes.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/genes.h). They have no options. In a stored world you can change them by hand, on its [line `layers`](Evo-reference-files-versions#ground-carcasses-roads-and-stores).

In the code, `World::carcasses()` gives what lies where, or nothing when the option is off. Ask `body_radius()`, `scale_of()` and `most_energy()` with the creature and the settings for its size as it is at that moment. The `scale_of()` that takes only a body answers for a grown one.
