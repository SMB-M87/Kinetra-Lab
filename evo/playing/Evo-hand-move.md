# Moving one of Evo's creatures by hand

What would this creature do over there? You can wait until it wanders to the other side by itself, or you can put it there. In [LAB](Evo-playing#two-views-play-and-lab) your hand can pick up one creature and put it down somewhere else. It stays the same creature with the same mind, so whatever it does next comes from the place. This page tells how, where the hand refuses, and what the move does to the creature and the run.

## Table of contents

- [Try it](#try-it)
- [Letting go](#letting-go)
- [Where it can stand](#where-it-can-stand)
- [What the creature keeps](#what-the-creature-keeps)
- [What it does to the run](#what-it-does-to-the-run)
- [In the code](#in-the-code)

[Helping Evo's creatures with the hand](Evo-hand) · [Playing Evo](Evo-playing) · [Documentation index](Home)

## Try it

Switch to LAB, click a grazer that carries something, and choose MOVE in its menu. You have taken it up. Now point far from its camp: a ring as large as its body goes with the pointer, and the last line of the menu says "Puts it down here. It chooses anew where to go." Click, and there it stands. Does it find its way home?

Until that second click nothing changes in the world. The creature walks on, eats and can even die; only the window remembers which one you chose. You can drag the view or zoom out to find a place, also when the creature itself leaves the window.

By touch you tap the line MOVE twice, as every line [that is not lit yet](Evo-hand#by-touch), and then tap the place. A finger has no pointer that the ring could follow, so you see the ring only after a tap on a place that refuses.

## Letting go

You changed your mind? Each of these lets the creature go and leaves no trace:

- a click on the creature itself or on its name, where a near miss counts too;
- a right click, or a finger held still;
- the line MOVE again;
- another line of the menu, which then does its own work.

The menu closes by itself when the creature dies or you go back to PLAY.

## Where it can stand

The hand puts a creature only where it could stand by itself. Otherwise the ring is dim, the menu says why, and a click does nothing. It refuses:

- outside the world;
- in a rock, a wall, the river or the rift while its gate is shut;
- under [the water of a flood](Evo-hand-flood);
- on another creature, in a world where [bodies](Evo-bodies-and-ecology) take up room.

The creature needs room for its *own* body, so a large one can be refused where a small one fits. In the open world a rock refuses also on ground that nobody has seen yet, and asking does not reveal that ground.

## What the creature keeps

It keeps its energy, its age, its brain and whatever it carries or hauls. It starts at rest and chooses anew where to go. A hunter can be moved as well, and hunts from its new place.

In a world with a [river](Evo-habitats-river) a grazer's trip starts again where you put it down. Stone that you moved home by hand is therefore no crossing in the statistics, which tell what creatures did themselves. A grazer on the far bank still knows the ford it came by. One that never crossed knows none, and heads straight for home.

## What it does to the run

A move marks the world as [touched](Evo-hand#a-touched-run), and the statistics count it.

A [region](Evo-habitats-regions) where you put a grazer counts as reached. So in a run whose goal is the river, your hand can win it. That is meant: LAB is for trying things, and the count shows that you helped.

## In the code

The world hears only about the second click, as one act: `World::move_creature(id, point)` in [hand_move.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/hand_move.cpp). [A program](Evo-reference-control#the-commands) does the same with `hand move`, so a recorded run repeats a move to the tick.

- **One question decides where a creature can stand.** `World::standing_for(creature, point)` answers `free` or the reason why not. The ring, the menu's sentence, the command and the act all ask it. `World::standing(point, radius)` is the same question without a creature, so it knows nothing of others who stand there.
- **Who is taken up belongs to the menu, not to the world:** `HandMenu::lifted()`, with the place pointed at in `aim()`. A stored world knows nothing of it.
- **Whatever the window remembers of a creature's way must be forgotten at a move,** or a line is drawn across land that nobody walked. `Application::forget_way_here()` does that for the trail, the gait, the last steps and [the arrows of families that moved](Evo-window-zoom-land#a-creature-moved-by-hand). A new memory of that kind belongs there too.
- **The count is `moved`** on the line `hand` of [a stored world](Evo-reference-files-versions#the-hand-rules-and-minds), written only after a move.

Why it takes two clicks is with the [decisions](Evo-decisions-window-hand#the-strong-tools-of-lab), and what the tests hold with [the tests of the hand](Evo-tests-window-hand#the-move).
