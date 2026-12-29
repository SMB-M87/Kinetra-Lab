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

FIRE, FLOOD, DROUGHT, HUNTERS and MOVE are for experiments and have no charges. FLOOD shows what a closed way does to roads and camps, DROUGHT a reserve against a lean minute, HUNTERS shelter against a threat, and MOVE what a creature learned that works in another place.

**[FLOOD](Evo-hand-flood) is a rock that comes and goes.** Creatures already know how to live with rocks, so the water needs no new behavior: they sense it, slide along it, and look for no partner or road through it. It covers a circle of 6 units for a minute, one at a time.

- **The rule holds for the whole circle at once**, and only the drawing rises and falls. That is one rule to store and test instead of a circle that grows.
- **Nobody drowns.** The current carries everyone out along the shortest free way, whatever they want. A crowd between water and rock can leave no dry place, so whoever has no room may stand at the edge with a quarter of its body in the water.
- **What lies under water is no goal.** Otherwise a creature would wait hungry at the edge for a minute. What lies *behind* it stays a goal, as behind a rock.
- **A road is left by the smallest dry turn**, however worn the other ways are. When wear counted too, a load swung between the water's edge and the worn road and never came home.
- **Two waits are accepted**, at a narrow gap and at a ford that is only just dry ([when creatures wait](Evo-hand-flood#when-creatures-wait)). They end with the water.

**DROUGHT halves wild growth for one minute, everywhere.** Fields ripen as before, because they are the reserve whose worth a drought should show. The world keeps the *ticks* that are left, so a stored drought goes on exactly. A colored band along the edges says "everywhere" without dulling the plants you want to watch, and the countdown stays visible when the menu is gone. With the plant ecology the meadow still grows about four fifths, since thinner plants crowd each other less.

**HUNTERS releases a pack of three.** They are copies of a hunter that the hand holds *apart* from the world's founders. A founder in the world would switch on the hunters' rescue, and they would stay for ever. This way the pack lives while it catches and then dies out, which is the lesson.

The world of the release and the launcher's cards need no school, so their hunter is stored in [open.hunter](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/worlds/open.hunter). In a world without one, HUNTERS is dimmed and its card says why.

**[MOVE](Evo-hand-move) takes two clicks,** because it needs a creature and a place. Dragging the creature would fight with dragging the view. The world changes only at the second click, so letting go leaves no trace and a recorded run holds one command.

- **It refuses where a creature could not stand by itself.** On unseen ground too, or the creature would sit in a rock as soon as that ground is seen.
- **A trip starts again, but the ford stays known.** The statistics should tell what creatures did, and the hand should take away nothing they learned.
- **It may win a run whose goal is a place.** LAB is for trying things, the hand's food helps a run along as well, and the count tells it.

## Still open

- Is something missed now that no row of tools is always in view, such as seeing your charges at all times?
- Should Escape close the menu first? It does what it does everywhere, also with a menu open.
- Is a full hand after a restart too generous?
- Should a flood stay harmless, or drown whoever is caught in it?
- Should a move by hand be able to win a run?
- Should Escape let go of a creature that is taken up?
