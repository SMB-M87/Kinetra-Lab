# Why Evo's screen and hand work this way

Evo opens on one small creature with a name, in a meadow, with nothing else to read. The numbers, the brain and the tools for experiments are all there, but behind a button. This page explains why the screen shows so little, and why the hand, the camera and the drawing behave as they do.

## Table of contents

- [One creature to follow](#one-creature-to-follow)
- [Numbers only when asked](#numbers-only-when-asked)
- [A hand that waits for a click](#a-hand-that-waits-for-a-click)
- [PLAY and LAB](#play-and-lab)
- [Pointer and finger](#pointer-and-finger)
- [Drawing changes nothing](#drawing-changes-nothing)
- [Brains and explain cards](#brains-and-explain-cards)
- [Still open](#still-open)

[Evo: decisions](Evo-decisions) · [Documentation index](Home)

Subpages: [Why Evo's hand opens a menu where you click](Evo-decisions-window-hand) · [Why Evo's statistics are one bar](Evo-decisions-window-statistics)

Most of these reasons are only here; the older ones have a longer version in the [decision log](History-evo-decision-log). What the window shows is described in the [reference](Evo-reference).

## One creature to follow

Every card starts one graduate of the stored schools in a [sparse meadow](Evo-decisions-world#one-lines-sparse-meadow-and-its-nights), without rescue. You have a creature that is yours at once, also on the web, because a stored graduate needs no school first.

**The seed names the founder.** On seed 1 it is YARA. Each seed then has its own story, and restarting with the next seed gives the next name. There are 48 names, and the draw changes no run.

**The line keeps that name.** If you rename the founder, the name above it changes, while the chronicle still tells of "Yara's line", as a family name would.

**When the followed creature dies, the camera takes the oldest living grazer.** A founder dies of age within two minutes, and otherwise the story would end there. A click on that same creature does not end this: it is how a new player finds FOOD, and otherwise the camera would soon stand over a body with the family gone from the screen. A click on another creature is a choice for that one, so the camera stays with it, also after its death. A click on the ground or a camp, a pan, a jump or another way of taking the camera ends it for good.

**The ladder is a row of chips with times.** A ring around the creature fills until it splits, and the first child gets a mark. The ladder counts a rung at its first sign, by the same rule as the measuring tool, so the window shows the times of the [findings](Evo-findings-line).

## Numbers only when asked

The play screen holds the ladder, the world and, in the open world, the map. STATS opens the numbers as one sheet from the bottom, because numbers beside the world drew the eye away from it. [Why that sheet is a picture](Evo-decisions-window-statistics) has a page of its own.

On a phone the sheet covers the touch controls and takes their touches, because a control you cannot see must not act.

The open world has a map and a jump to the next group (G), largest first. Creatures wander off there, and the camera shows only a part. A group is everyone within two sense reaches of another member. On a phone the map takes at most half the width and folds to its title.

There is no tour: a first start should show a living world, and the cards behind `?` explain everything on screen.

## A hand that waits for a click

The hand takes no room on the screen. You click the ground, a camp or a creature, and a small menu beside it offers the tools that work there. Playing gives you FOOD, WOOD and STONE with a few charges each, so that every use is a choice. [Why the hand opens a menu where you click](Evo-decisions-window-hand) has a page of its own.

## PLAY and LAB

Whoever follows a family and whoever wants to know why a creature turns need different screens, and the second had to open a developer's menu. Hence [two views](Evo-playing#two-views-play-and-lab) of one world. The switch changes nothing else, so you can look and go back without losing the moment.

- **A tool lives in one view.** LAB has the panel, the SEE row and [the strong tools](Evo-decisions-window-hand#the-strong-tools-of-lab); debug mode keeps time, overlays and the whole brain, for developers. In PLAY a click on a creature opens no panel.
- **LAB starts with SENSES and GOALS lit**, because the two together explain most turns.
- **One row or two at the top depends on the window's width**, not on the device, so a narrow window and a phone look alike.

## Pointer and finger

**Zooming changes what is drawn, not only its size.** Why each distance has its own picture, and why looking from afar explores nothing, is with [the levels of the zoom](Evo-window-zoom).

**The camera moves by the pointer only.** You steer nobody in Evo, so the arrow keys, WASD and a gamepad do nothing in the world; they belong to the labs with a player. A press becomes a drag at the same small distance for mouse and finger, so a drag never selects by accident.

**One finger does three things.** A short tap is a click, a drag pans, and holding still for 0.4 seconds is a right click, which opens the hand's menu without choosing anything. A ring closes around the finger to say that the hold counts, and appears only where it will. A finger that has just opened a menu is ignored until it lifts, so that one gesture never does two things. A drag that starts on the map, the top bar or a panel is theirs and does not pan.

**Pause, single step and slow motion stay in debug mode.** Whether they should be reachable by touch without it is still open.

## Drawing changes nothing

Everything here is only drawn. No rule reads it, so it cannot change a world.

- **The view tips the camera, not the world.** Walls and rocks are kept low, so that at an angle they hide almost no creature.
- **Creatures move smoothly between their last two ticks.** The window never guesses the next one.
- **Legs follow distance, not time.** A gait turns like a wheel, so a standing creature stands still at any frame rate. Round bodies trot, long ones row and bend their tail.
- **A body leans into its turn**, and a long tail swings out, as with a fish or a lizard.
- **At high speed a trail shows where a creature came from**, or it would seem to vanish.
- **With the plant ecology the floor dims at night to 45%**, dark enough to see, light enough to find the creatures.

## Brains and explain cards

**The brain panel shows one line of attention**, to the object a mind attends to most, wider as its weight grows. A line to every object would clutter; the four are listed below it. The panel flashes green after a pleasant surprise and red after a bad one, as bright as the error, so a first meal stands out. A unit is called slow from a time constant of two decisions, since below that it behaves as a reflex.

**The world's name sits at the top**, and its card tells what the world is for, which players did not see without it. In ONE LINE the ladder stands there.

**Every explain card stays reachable.** Things register in the order they are drawn, and circles and outlines go *beneath* the objects inside them; otherwise a debug circle would hide the card of each creature in it. Rows that mean the same share a card: one per group of senses instead of 32, and one per kind of event in the chronicle. A craft is explained by the thing it makes.

## Still open

- Should the menu show the name of the line instead of ONE LINE?
- A line keeps the name its seed gave it. Should it change when you rename the founder?
- Should the switch between PLAY and LAB have a key?
- Should the G button of a phone rise above the statistics in PLAY, as it does in LAB?
- Should FAMILY show the whole line, back to its founder?
