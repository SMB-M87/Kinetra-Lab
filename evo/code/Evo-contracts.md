# What must stay true in Evo

Evo compares worlds: one with fire and one without, today's rules against last month's. That only means something if everything else is exactly equal. This page lists the promises that make it so. If you change Evo's code, these are what you must not break, and most have a test that will tell you when you do.

## Table of contents

- [The same seed, the same world](#the-same-seed-the-same-world)
- [What is off changes nothing](#what-is-off-changes-nothing)
- [A restored world is the stored world](#a-restored-world-is-the-stored-world)
- [Watching changes nothing](#watching-changes-nothing)
- [Everyone is accounted for](#everyone-is-accounted-for)
- [Who may see whom](#who-may-see-whom)

[How the code is laid out](Evo-structure) · [Evo](Evo) · [Documentation index](Home)

## The same seed, the same world

The same settings, seed and founders give the same world after every tick, on Linux, on Windows and in a browser. Tests hold it to that with *fingerprints*: numbers computed from a whole world and recorded once, which every compiler must reproduce.

It takes some discipline:

- **Every random number and every length comes from Kinetra** ([random.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/random.h) and `math.h`), because the standard library gives different answers on different systems.
- **No angles.** A direction is a pair of coordinates, and which of the eight sectors something is in follows from comparing them. Sines and cosines would bring in the system's math library.
- **Everything has an order.** Creatures are handled oldest first, pairs of overlapping bodies by their place in the list.

The rules that all labs share are on the [labs' page](Labs#determinism).

## What is off changes nothing

Each option adds one thing to the world and is off unless you ask for it. Off means *off*: the world decides nothing by it and does not even draw a random number for it. A world without hunters is the same as before hunters were ever written. So all recorded fingerprints stay valid when an option is added, and so does the stored open world.

That works because random numbers come from separate *streams*. Where things appear, how brains change, whether a try at a craft catches, how bodies drift: each draws from its own. If they shared one, a single extra draw anywhere would shift all that follows.

The four [rules you change in LAB](Evo-rules) keep to this as well: a world whose rules never moved has the fingerprint and the file it always had. Moving one draws no random number.

Files follow the same rule. A world that uses nothing new is written exactly as it always was ([versions](Evo-reference-files#versions)).

The pages of the options say what "off" means for each: [bodies and genes](Evo-bodies-and-ecology#what-always-holds), [minds](Evo-minds#invariants), [settling](Evo-settling#what-always-holds), [ground and seasons](Evo-ground#what-always-holds), [carcasses and growth](Evo-carcasses-and-growth#what-always-holds), [roads and stores](Evo-roads-and-stores#what-always-holds), [bonds](Evo-family-and-bonds#what-always-holds) and [the river](Evo-habitats-river#what-always-holds).

## A restored world is the stored world

Store a world, read it back under the same settings, and run it on. After any number of ticks it is the world the original would have been, and it writes the same file again.

What can be worked out from the rest is not in the file but made again, and it has to be made in the same order: the surfaces to bump into, from rocks, walls and edges; the open land, from its seed and the squares seen.

A *snapshot* is the same thing in the form all labs share ([diagnostics](Shared-diagnostics#snapshots)). It carries a fingerprint, and one that does not match the world it describes is refused. When a run without a window fails in the middle of a tick, it leaves a snapshot and the last lines of its log behind, so that you can look at the moment it went wrong.

## Watching changes nothing

- **The index of places only makes things faster.** Lookups visit the same things in the same order as a pass over everything ([how](Evo-structure#the-index-of-places)). If you make a search reach farther, the list made ahead for it has to reach at least as far.
- **The largest body alive sets the reach.** Searches for sensing, touching and hunting start from the largest radius at that moment, never less than the ordinary one.
- **An observer only reads.** It gets the world as `const`. An [observed run](Evo-reference-observed) is the same as one that nobody observed. A `WorldWatcher` hears `begin`, a `tick` after each tick, `restart` with the old world and the new one, and `end`; `end` may not throw. It opens the new run before it ends the old one, so a restart that cannot be observed is refused and changes nothing.
- **Drawing only reads.** Positions between two ticks, legs, tails and heights exist for the window only. [Changing the view](Shared-views) changes no run: the extra land that a tilted view shows comes from `TerrainLook`, and the world does not lay it out.

## Everyone is accounted for

The living are the founders, plus the born, plus those that walked in, minus those that starved, grew old, were caught or left at dawn. The counts must always add up. With [plants under a star](Evo-bodies-and-ecology-plants#books-that-balance) the same goes for energy and nutrients, and with [carcasses](Evo-carcasses-and-growth#what-always-holds) for what the dead leave.

A creature that walks in carries the handicap of its founder, as a child carries its parent's. Otherwise a deaf line would slowly learn to hear.

A line that is [sent in](Evo-schools-and-duels-world#send-a-creature-of-your-own) comes in whole or not at all. `World::admit_line()` works on a copy and puts it in place at the end, so a refusal leaves the world as it was, with its random streams and the land seen so far. It checks for itself that the world does not tell the story of one line (`tells_one_line()`), so that every caller is refused alike.

Bodies are pushed apart only where they overlap, without a random number. A world whose bodies pass through each other therefore still runs exactly as it did before bodies existed.

## Who may see whom

- **The logic depends on the computing half of Kinetra** and on the labs' helpers that need no window. It opens no file and draws nothing.
- **Only the school may include other labs**, and it only reads them.
- **The look comes from a theme.** Panels and text take their colors from `evo::theme()` in [theme.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/theme.h), a calm one with a mint accent, as [in every lab](Shared-look#its-look-is-its-theme). The colors of the world itself are Evo's own, and a test checks that the brain panel's colors stay apart for every kind of color vision.

Next: [Changing Evo](Evo-changing).
