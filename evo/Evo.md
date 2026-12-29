# Evo: a small world of artificial life

Evo is a small world of artificial life. Creatures with tiny brains look for food, have children that differ a little from them, and die. Nobody programs what they do and nobody gives them points. Over the generations you can watch families spread and vanish, hunters chase them, and tribes that find out how to make fire build huts and fields around it.

![Grazers carry wood and stone to the camps of their tribes, where fires burn and huts and a field appear](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/evo-camps-clip.gif)

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Run it](#run-it)
- [Controls](#controls)
- [What you see](#what-you-see)
- [One creature's life](#one-creatures-life)
- [How it works](#how-it-works)
- [Settling: camps, fire and the crafts](#settling-camps-fire-and-the-crafts)
- [Places, hunters and night](#places-hunters-and-night)
- [What can be switched on](#what-can-be-switched-on)
- [Structure](#structure)
- [Tests](#tests)

[Parent guide](Labs) · [Project overview](Project-overview) · [Documentation index](Home)

Subpages: [Playing Evo](Evo-playing) · [The life of a creature](Evo-creature) · [Settling](Evo-settling) · [Habitats](Evo-habitats) · [Schools and duels](Evo-schools-and-duels) · [Bodies and genes](Evo-bodies-and-ecology) · [Minds and learning](Evo-minds) · [The command line](Evo-reference) · [How the code is laid out](Evo-structure) · [Where Evo is going](Evo-redesign) · [Findings](Evo-findings) · [Decisions](Evo-decisions) · [Tests](Evo-tests) · [What is still open](Evo-open)

## Purpose and scope

The other labs have characters that follow rules a person wrote. Evo asks what happens when such characters are only the beginning. Its first creatures learned to move by copying them. From there on, evolution takes over: whoever finds enough food leaves children, whoever does not is gone.

There is no score and no goal that the creatures are trained toward. That makes Evo a world to watch, not a tool that finds the best brain. No language model is involved anywhere; a brain here is 435 numbers.

Two habits run through everything. The same seed always gives the same world, on every computer. And what this wiki says about the creatures is measured over several seeds ([findings](Evo-findings)), because one run proves nothing: a family may win simply by luck.

## Run it

Start the [launcher](Launcher), choose EVO and take the first card, **ONE LINE**. You get one creature in a sparse meadow and follow her family, until it lays out its first field or dies out. The other cards, **MAZE**, **RIFT** and **RIVER**, start the same [large world](Evo-habitats-regions) at another place. **OPEN WORLD** goes on with a world in which four tribes already live, and to which you can [send a creature of your own](Evo-playing-newcomer).

The lab also has a program of its own, which can do much more:

```sh
cmake --preset release
cmake --build --preset release --target kinetra_evo
./build-release/kinetra_evo --seed 1                            # a meadow in a window
./build-release/kinetra_evo --seed 1 --hunters demo --settle    # with hunters and camps
./build-release/kinetra_evo --seed 1 --seconds 300 --report 30  # no window: numbers every 30 s
```

It first sends its founders to school and tells how that went. The five minutes of the last example, school included, take about two seconds. [The command line](Evo-reference) has more examples and every option.

## Controls

Drag to move the camera, use the wheel to zoom, and click a creature to follow it. Each click, on a creature, a camp or the ground, also opens a small menu with what your hand can do there, such as giving food; a right click opens only the menu. On a phone you tap, drag, and hold one finger still. `?` explains whatever you point at.

[Playing Evo](Evo-playing) has all controls, the goals of a family and the two views, PLAY and LAB. [How a run ends](Evo-playing-end) explains the card at the end. [The hand](Evo-hand) tells what your help can do and why it runs out.

## What you see

Discs are *grazers*, which eat the green food. The color of a disc's rim is its *tribe*: everyone who descends from the same school or founder. Red rings are *hunters*, which eat grazers. A pale circle means that a creature is calling. A ring on the ground in a tribe's color is a camp, with its pile, its hearth and what the tribe has built.

Press LAB, click a creature, and you can look into its head. Debug mode shows the whole brain, as in this clip:

![A maze in LAB: every creature with its sensing range around it, and on the right the panel of the selected one, with its senses and its brain at work](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/evo-brain-clip.gif)

Each square is a number in its brain at that moment, orange when positive and blue when negative. [Reading the world](Evo-window) explains every shape and sign, [Statistics and map](Evo-panels) the numbers behind STATS, and [Changing the rules](Evo-rules) the sliders behind RULES.

## One creature's life

Follow one grazer. It was born with 2 units of energy. It smells a piece of food, its brain pushes it that way, and touching the food gives it one unit. Being alive and moving cost energy all the time, so it cannot rest for long. At 4 units it splits off a child, which costs it 2. The child has the same brain with small random errors. Perhaps it turns a bit too late at every rock, perhaps a bit sooner than its parent.

If it runs out of energy it dies, and after 90 seconds it dies anyway. The meadow grows only so much food, so a family that finds it slightly faster slowly takes the place of the others. [The life of a creature](Evo-creature) has the senses, the brain and the numbers.

## How it works

```mermaid
flowchart LR
    Teachers["Characters of the other labs"] -->|are copied| School
    School --> Founders
    Founders --> World["The world: sense, move, eat, breed, die"]
    World -->|a child, slightly changed| World
    World --> Window
    World --> Files["Census and files"]
```

*Takeaway:* school gives the first generation its skill; after that only birth and death shape the brains.

**School.** A random brain cannot even walk straight. So a founder first watches the characters of Demo, Dotio or i4sim walk to where they are going, and learns to do the same. "Go to that point, around what is in the way" then works for food as well. A second kind of school lets creatures evolve in a maze or a meadow for a while and keeps the best. [Schools and duels](Evo-schools-and-duels) explains both, and how to send a friend a creature as a line of text and let it fight yours. The launcher's worlds start from creatures that have already been through this, so you never wait for a school.

**The world** then runs by itself, sixty steps per simulated second. It can be [stored and continued](Evo-reference-files), [observed](Evo-reference-observed) and analyzed later, or [steered by a program](Evo-reference-control). The [world of the release](Evo-schools-and-duels-world), with four tribes, is a stored one that goes on from version to version.

## Settling: camps, fire and the crafts

In a settling world grazers that have eaten well pick up wood and stone and bring them together in camps. There one of them may discover fire, by trying: one try in twenty catches. A fire keeps hunters away. Its owner's children know how to make one, and so does every member of the tribe that has stood in its light.

After fire come huts, fields, carts, kilns, engines and mines, always in that order. This knowledge is in nobody's genes, and it can be lost. [Settling](Evo-settling) tells how a village begins, and [The crafts](Evo-settling-crafts) what each step costs and brings.

## Places, hunters and night

A world can be an open meadow, a maze, a land behind a gate, an endless map or a meadow with a river: see [Habitats](Evo-habitats). The launcher starts [one large world](Evo-habitats-regions) that holds them all. Hunters may live in it, or come in packs at night, and creatures can call to each other without anyone having decided what a call means: see [Hunters, night and calls](Evo-habitats-night).

## What can be switched on

Everything beyond the basic meadow is an option, off until you or a launcher card asks for it. A world without an option is exactly the world from before that option existed, so its effect can be measured by itself. Besides settling, hunters and habitats there are:

- **[Bodies and genes](Evo-bodies-and-ecology)**: weight and momentum (on in new worlds), and size and character that evolve.
- **[A star and plants](Evo-bodies-and-ecology-plants)**: food that grows from light, with energy that always adds up.
- **[A ground that wears, and seasons](Evo-ground)**: places that can be used up, and a year.
- **[Carcasses and growth](Evo-carcasses-and-growth)**: the dead feed others, and children start small.
- **[Bonds](Evo-family-and-bonds)**: grazers that live side by side get to know each other, and two can [have a child together](Evo-family-and-bonds-parents) and [look after each other](Evo-family-and-bonds-acts).
- **[Roads and stores](Evo-roads-and-stores)**: ways that loads wear into roads, and camps that keep more and share it.
- **[Minds and learning](Evo-minds)**: brains with memory, and learning during life.

Several were expected to beat the plain version but did not, so they are off.

## Structure

The world and its rules are a library that runs without a window. The drawing, the school and the storage are built around it. [How the code is laid out](Evo-structure) shows the parts and where each rule is, [What must stay true](Evo-contracts) the promises you must not break, and [Changing Evo](Evo-changing) has a recipe for each kind of addition. Why things are as they are is in the [decisions](Evo-decisions), and what Evo is to become in [Where Evo is going](Evo-redesign).

## Tests

Tests check the rules, the files and the window; the [tests guide](Evo-tests) has the commands and what each area covers. They do not check whether evolution leads anywhere or what an option is worth. That is measured, not asserted, and it is in the [findings](Evo-findings).
