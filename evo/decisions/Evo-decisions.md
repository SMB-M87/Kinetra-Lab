# Why Evo is built the way it is

Evo is a world where creatures eat, breed, die and slowly learn to live together, and where nobody tells them how. Such a world can be built in a hundred ways. These pages explain why it is built this way: which choice was made, what it costs, and what would break if you changed it.

## Table of contents

- [The choices that shape everything](#the-choices-that-shape-everything)
- [Brains and schools](#brains-and-schools)
- [The world, its bodies and its ecology](#the-world-its-bodies-and-its-ecology)
- [Camps, crafts and the river](#camps-crafts-and-the-river)
- [Files and codes](#files-and-codes)
- [One world and an ending](#one-world-and-an-ending)
- [The screen and the hand](#the-screen-and-the-hand)
- [Options that stayed options](#options-that-stayed-options)

[Evo](Evo) · [Project overview](Project-overview) · [Documentation index](Home)

Subpages: [Why brains and schools work this way](Evo-decisions-minds) · [Why the world and its bodies work this way](Evo-decisions-world) · [Why the ground and the seasons work this way](Evo-decisions-world-ground) · [Why carcasses and growing children work this way](Evo-decisions-world-carcasses) · [Why camps, crafts and the river work this way](Evo-decisions-settling) · [Why roads and stores work this way](Evo-decisions-settling-roads) · [Why files and codes look as they do](Evo-decisions-formats) · [Why one large world, and an end to a run](Evo-decisions-line) · [Why the screen and the hand work this way](Evo-decisions-window) · [Why the hand opens a menu where you click](Evo-decisions-window-hand) · [Why the statistics are one bar](Evo-decisions-window-statistics)

## The choices that shape everything

Five choices return on every page. If you know these, you can predict most of the others.

**Nobody keeps score.** There is no fitness function. A creature that eats has children, and one that does not, dies. Evo is a world to watch and not a machine that searches for the best creature. When you ask "is this line better?", you have to find out in the world itself, by a duel or a count of the living.

**What you learn is yours, what you inherit is your line's.** A creature can learn during its life, but its children get the brain it was born with. So learning and evolution can each be switched off, and you can see what the other does.

**Creatures learn to walk, and the rest is a fixed job.** The brain decides where to go. Fetching wood, lighting a fire and raising a hut are rules that any fed creature follows. *Knowing how* to do them passes from one to another at the fire, and can be lost. That is why a brain from the first version can still settle today.

**The same seed gives the same world.** On every computer and every compiler, to the last bit. This rule forbids a surprising number of things: a random draw that a window causes, a sum in another order, a mathematical function that differs between libraries. It pays back every day, because a recorded run proves that a change did not touch what it should not touch.

**Something new starts switched off.** A new gene has the value that gives the old world; a new kind of brain, movement or food is an option. Only a measurement against the present world makes it the default. That is slower than just changing things, but the world of the release never changes by surprise, and old files and findings keep their meaning.

## Brains and schools

Creatures start with what they copied from the agents in the other labs. School and meadow use the same senses, or a pupil would learn the answer to the wrong question. A habitat has no teacher, so its school is evolution in that habitat, and whoever has the most children graduates.

The brain has a fixed shape. Everything added later stands beside it: body, temperament, mutation rate, and an optional *mind* with memory and attention. A call has no meaning given to it, because giving it one would answer the question. [Read the reasons](Evo-decisions-minds).

## The world, its bodies and its ecology

A release has one open world, the same for everyone. Bodies push each other aside, and a larger one pays for its size by a law measured on real animals. Hunters are a line of their own. An alternative ecology counts every unit of energy from the star to the soil, in whole numbers, so that nothing can leak unseen.

A world that starts with one creature gets a sparse meadow, so that you can follow the family, and nights that make fire worth having. [Read the reasons](Evo-decisions-world).

A ground can wear out and a year can turn, but only when you ask: worn ground cost lives without making families move. [Read the reasons](Evo-decisions-world-ground).

The dead can lie as food for others and children can start small, also only when you ask: small children alone cost families their lives. [Read the reasons](Evo-decisions-world-carcasses).

Grazers can get to know each other, again only when you ask: a bond counts both ways, and family is kept apart. [Read the reasons](Evo-family-and-bonds#why-it-works-this-way). Two with a bond can have a child, and one alone has to eat itself full first. [Read the reasons](Evo-family-and-bonds-parents#why-it-works-this-way). Staying near, sharing food and calling to a friend are three separate switches, so that each can be measured alone. [Read the reasons](Evo-family-and-bonds-acts#why-it-works-this-way).

## Camps, crafts and the river

The crafts come in a fixed order, from fire to an engine, so that a run tells a story. Most of their prices were set after something went wrong: piles that stayed full, fires that went out, carts that took all the wood. The river map puts all stone on the other side and asks whether a family learns the way. [Read the reasons](Evo-decisions-settling).

## Files and codes

A stored world holds everything, so it goes on tick for tick. A creature fits in a chat message. Each file is written in the oldest format that can hold it, so that old files keep working and prove it on every build. [Read the reasons](Evo-decisions-formats).

## One world and an ending

The launcher's cards start one large world at four places, so that a family finds the next question by itself. A run is won with the first field, or at the river from the places where no family got to a field. A run that ends is a story you can compare with the next. [Read the reasons](Evo-decisions-line).

## The screen and the hand

The screen starts with one named creature. Numbers come when you ask for them, and the hand has a few charges, so that using it is a choice. You click a thing, and a menu beside it says [what the hand can do there](Evo-decisions-window-hand). What the window draws never influences the world. [Read the reasons](Evo-decisions-window).

In LAB the rules of the world are sliders, and a changed rule is part of the world: stored, replayed and observed with it. [Read the reasons](Evo-rules#why-it-works-this-way).

## Options that stayed options

Version 0.3.0 added several ways to live and learn. Each was then measured on eight seeds, one at a time, against a threshold written down beforehand. One became the default: bodies with momentum. The others are still there to try:

- **minds** (`--brain-kind mind`) and their **reward** (`--reward`), because they did not beat the plain brain;
- the **closed ecology** (`--ecology flow`), because fire almost disappeared from the world;
- **drifting genes**, because every body shrank and the crowd became too slow to compute;
- **two extra kinds of lessons**, because the pupils got worse.

[Which options became the default](Evo-findings-options) has the numbers.

The [decision log](History-evo-decision-log) holds the reasons of the first versions at full length, in the order in which they were made, including choices that were later replaced.
