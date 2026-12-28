# Why Evo's hand opens a menu where you click

A newcomer who wants to feed a creature should not first have to learn a row of tools, their keys and what each one works on. So Evo turns it around: you click the thing, and it says what your hand can do for it. This page explains that choice, why the menu behaves as it does, and why the tools have the strength they have.

## Table of contents

- [The thing first, then the tool](#the-thing-first-then-the-tool)
- [A menu you can trust](#a-menu-you-can-trust)
- [Three charges](#three-charges)
- [The strong tools of LAB](#the-strong-tools-of-lab)
- [Still open](#still-open)

[Evo's screen and hand](Evo-decisions-window) · [Evo: decisions](Evo-decisions) · [Documentation index](Home)

What the hand does is described in [the hand](Evo-hand).

## The thing first, then the tool

With a tool *in hand* you pick first and aim afterwards. That asks you to know the tools before you can use one, and on a phone their buttons covered the world. With the menu there is nothing in hand, and nothing on the screen until you ask.

**A creature's click is shared, not taken.** It follows the creature, as before, and the menu opens beside it. That is why the menu has no line FOLLOW: the click has done it already. The right click and the held finger open the menu without touching whom you follow.

**A camp comes before a creature that is only near.** The body of a creature under the pointer wins, then a name, then the camp. In a full camp somebody is always near, so in another order the camp could never be clicked.

**Only what you can see can be clicked.** From afar a camp counts as wide as its light is drawn, and creatures that are not drawn do not count. At the edge of the window a creature counts only when part of it shows. So every menu that opens has something to stand beside.

## A menu you can trust

**It shows before it acts.** The first line is lit at once, with its reach in the world. By touch the first tap on another line only shows, because a finger cannot point without pressing.

**A tool that cannot work now stays, dimmed, and says why.** A line that vanished would leave you wondering whether it ever existed. A tool that never works on such a thing is not listed.

**The box holds still.** A box that followed the camera or a walking creature could not be pressed.

**It steps aside for panels.** In a few small windows with several panels open no place is free. There it covers as little as it can, and a press on it is always its own, because what you see on top should take the press.

**It stays while a charge is left,** so that three gifts are not three menus. A click on the ground beside it only closes it, or closing would let go of your creature by accident.

## Three charges

FOOD, WOOD and STONE have three charges each, and one comes back every ten seconds. Charges turn each use into a choice. They count the *world's* time, so speeding up or pausing is fair. A restart gives a full hand.

- **WOOD gives a camp five pieces.** A fire burns one every 12 seconds, so five last through a night of 60.
- **STONE gives four**, which is what a kiln needs, the largest single demand.
- **FOOD goes above the food limit** and comes from the world's random stream. It is yours and not the meadow's growth, so the limit does not take it away, and the same touches give the same world again. In the open world your food never moves, while the meadow's own food is cleared away far from every creature.

The menu exists only in the window. A run you touched says so in the statistics of debug mode and in its file, so nobody mistakes it for a measurement.

## The strong tools of LAB

FIRE, DROUGHT and HUNTERS are for experiments and have no charges. DROUGHT shows a reserve against a lean minute, HUNTERS shelter against a threat.

**DROUGHT halves wild growth for one minute, everywhere.** Fields ripen as before, because they are the reserve whose worth a drought should show. The world keeps the *ticks* that are left, so a stored drought goes on exactly. A colored band along the edges says "everywhere" without dulling the plants you want to watch, and the countdown stays visible when the menu is gone. With the plant ecology the meadow still grows about four fifths, since thinner plants crowd each other less.

**HUNTERS releases a pack of three.** They are copies of a hunter that the hand holds *apart* from the world's founders. A founder in the world would switch on the hunters' rescue, and they would stay for ever. This way the pack lives while it catches and then dies out, which is the lesson.

The world of the release and the launcher's cards need no school, so their hunter is stored in [open.hunter](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/worlds/open.hunter). In a world without one, HUNTERS is dimmed and its card says why.

## Still open

- Is something missed now that no row of tools is always in view, such as seeing your charges at all times?
- Should Escape close the menu first? It does what it does everywhere, also with a menu open.
- Is a full hand after a restart too generous?
- Two tools wait. MOVE, to pick up a creature, needs a second click for the place; FLOOD needs water in collision, senses, food and camps.
