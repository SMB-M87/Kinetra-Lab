# Reading what you see in Evo's world

The window shows Evo's world from above, or [at an angle](#at-an-angle) if you like. Everything in it means something: a rim says which tribe a creature belongs to, a spark on its back that it knows how to make fire. This page tells you how to read what you see. It describes the world at the distance of a camp; [farther out and closer by](Evo-window-zoom) you see other things. If you forget, the button with the question mark explains anything you point at.

Subpages: [Births, deaths and worn soil](Evo-window-traces) · [From the whole world to one creature](Evo-window-zoom)

## Table of contents

- [Creatures](#creatures)
- [Signs above a creature](#signs-above-a-creature)
- [The ground](#the-ground)
- [Camps](#camps)
- [Roads and stores](#roads-and-stores)
- [Night](#night)
- [At an angle](#at-an-angle)
- [A brain at work](#a-brain-at-work)
- [The whole brain](#the-whole-brain)
- [Asking what something is](#asking-what-something-is)

[Evo](Evo) · [Documentation index](Home)

## Creatures

![Evo's meadow from above: grazers as discs in their tribes' orange, blue and green, some inside the pale circle of a call, among green food and gray rocks](https://github.com/SMB-M87/Kinetra-Lab/raw/main/launcher/previews/evo-meadow.png)

**Grazers** are discs with a rim in the color of their tribe. The tribe says which school the founders went to: orange for Demo, sky blue for Dotio and green for i4sim. In the [world of the release](Evo-schools-and-duels-world) they are the meadow's orange, the maze's sky blue, the rift's green and the open world's yellow. A creature with more energy is brighter, and a light dot shows where it faces.

**Hunters** are rings in red around a dark core, whatever tribe they come from.

A larger body is drawn larger, a long one as a capsule. A child is drawn small until it has grown, and whoever dies leaves [a body with a mark for the cause](Evo-window-traces#the-dead). In a world where [bodies may drift](Evo-bodies-and-ecology#genes-beside-the-brain) a tribe turns into families with their own shade and size, and some carry a dark spot. The shade and the spot have no effect; they let you see relatives.

Round creatures walk on four small legs, long ones row with two fins and swing their tail. The legs move with the distance covered, so a creature that stands still really stands still. When it turns at speed it leans into the curve.

At high speed a creature may move farther than its own width between two pictures. It then leaves a dim trail, so that it does not seem to vanish. In slow motion the window draws the positions in between, so everything glides.

## Signs above a creature

- **A pale circle** around a creature: it is [calling](Evo-habitats-night#calls), the wider and brighter the louder.
- **Wood or stone** above it: what it carries.
- **A spark** on its back: it knows fire. Watch these to see a discovery spread through a tribe.
- **A name**: in ONE LINE the members of the family you follow have names, and you can name any creature yourself. In the open world [a line that was sent in](Evo-playing-newcomer#following-the-line) has its name over one of its members.
- **A mint ring** that fills up: the energy of the creature you follow in ONE LINE. When it is full, a child is born; with [two parents](Evo-family-and-bonds-parents) one may come sooner.

## The ground

Food is green; rocks and the walls of the maze are gray. Loose wood is brown sticks, loose stone pale squares. Where [the ground wears](Evo-window-traces#the-soil), pale soil gives less food and grass means rich soil. Where food grows in [patches](Evo-habitats#food-in-patches) the ground under a patch is richer.

A river is drawn in the color of water, its two fords as shallows with stepping stones, narrow above and wide below. With [plants under a star](Evo-bodies-and-ecology-plants) the ground itself changes: pale where the soil is poor, greener where plants stand, and dim in the dark half of the day.

## Camps

A camp is a round of trodden ground inside a ring in its tribe's color. Its pile lies as a row of wood above a row of stone, its hearth is a ring of stones, and a burning fire is a flame that warms the ground around it. As the tribe learns [more crafts](Evo-settling-crafts), more appears:

- a **hut**: a small brown house on its own trodden ground, which is how far it shelters;
- a **field**: dark soil in a fence, with a sprout for each seed;
- a **cart**: a small bed between two wheels, waiting at the edge or behind the grazer that pulls it;
- a **kiln**: a brick stack with a glowing mouth, under smoke that grays the ground it lies on;
- **metal**: a row of pale bars above the pile;
- an **engine**: a pale body on a dark wheel at the edge of its field;
- a **mine**: an entrance that goes dim when it is empty.

## Roads and stores

Only a world started with [`--roads on` or `--stores on`](Evo-roads-and-stores) has these; no launcher card does.

- A **road** is a brown way with a dark edge and two ruts, wider and lighter the more it is used. Where the whole meadow is trodden you see its busiest ways.
- A **trace** is a dotted line: a way that loads went over, too little worn to be a road.
- A **store** is a building with a door and a gabled roof, taller than a hut. One bar shows how full it is, wood and stone together. In 2D it lies below the walls, at an angle it runs around them.

## Night

In a world with [nights](Evo-habitats-night#night-and-day) the ground dims, and creatures and food lose color wherever no fire shines. Moonlit nights are silvery, the others darker. Fires burn a little brighter. What lies outside the light is where the hunters are.

## At an angle

Press TAB and the world tips over to [2.5D, then 3D](Shared-views). Now things have a height. Walls, huts and kilns stand up, smoke rises, and a creature is a low body with an eye. Its rings lie at its top, a little above its feet.

Some things look different from 2D. A hut may hide a creature behind it, or one that shelters inside. And you see rocks, walls and camps on ground that your creatures have not reached yet, which the [map](Evo-panels#the-map) does not show.

The creatures live the same run whichever view you choose.

## A brain at work

Why does she turn left there? Switch to [LAB](Evo-playing#two-views-play-and-lab) and click her. In the world you now see how far she senses, a line to what she is after, and gold lines to her parents and children. The panel at the right answers in three steps, from the top down:

- **GOAL** says in words what she is after: *To food*, *To the fire, carrying wood*, [*To its partner*](Evo-family-and-bonds-acts#staying-near) or *No goal in reach*. In a world with roads the line ends at the camp, but she may steer along a road beside it.
- **SENSES** are four bars: food (for a hunter its prey), rocks, hunters, and the call she hears, normally the loudest. The first three fill as the nearest one comes nearer, the last with loudness. She smells food from farther than she sees, so she can have a goal with no food in sight.
- **BRAIN AT WORK** shows how the one becomes the other. Her 32 inputs stand at the left in seven rows, where `ROCK x8` is the strongest of eight directions. In the middle are twelve hidden units, at the right the three outputs FWD, LEFT and CALL. CALL is the call she really makes, so it stays empty for a mute one. Orange is positive and blue negative. A thick line carries a strong signal at this moment, so you can follow one from HUNGER to the steering.

Above her brain stand her parents and children, and in a world with bonds her partner and how many she knows. [Family and bonds](Evo-family-and-bonds#seeing-it-in-lab) explains those rows and lines.

The title has her name or number, her generation, and her energy with the most she can store. RENAME gives a creature a name of up to 24 letters, digits, spaces or hyphens. The game pauses while you type; Enter saves, and Escape or a press beside the field cancels. The name lasts for this run.

Select a creature that is calling and lines run to everyone who heard it, each with an arrow for where that listener is going. Pause to look at them calmly.

## The whole brain

Seven rows are enough to follow a decision. Whoever works on brains wants all 32 inputs, and gets them in [debug mode](Evo-playing#settings-and-debug-mode): click a creature and the whole brain opens at the right.

![A maze in LAB: every creature with its sensing range around it, and on the right the panel of the selected one, with its senses and its brain at work](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/evo-brain-clip.gif)

Each square is one number at this moment, and the lines are the heaviest connections. When a wall comes near you can see in which direction it is felt, and follow it through to the steering.

A [mind](Evo-minds) shows more: next to each unit what it is moving toward, a teal frame around units with a long memory, and a white line to the object it pays most attention to.

HEARD BY counts who heard its call. LOCK CAMERA and NAME CREATURE do what FOLLOW and RENAME do in LAB.

## Asking what something is

Press `?` beside SETTINGS and rest the pointer on anything. A card tells what it is, why it matters and what to try. The card of a creature or of part of a camp starts with its own values of that moment, such as its age, its energy and what it knows. The world keeps running meanwhile.

A test requires that nothing on the screen lacks a card, in every world and with every debug layer on. The texts of all cards are on the [cards page](Evo-docs-cards); [Labs](Labs#explain-cards) tells how cards work.

The world is drawn in [world_drawing.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/presentation/world_drawing.cpp), the panels in [presentation.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/presentation/presentation.cpp), and LAB's part in [lab_view.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/presentation/lab_view.cpp). What the panel says, such as the goal in words, is worked out without a window in [inspection.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/inspection.h). It only reads the world: no rule depends on a lean, a trail or a leg.
