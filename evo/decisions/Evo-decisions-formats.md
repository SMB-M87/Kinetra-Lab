# Why Evo's files and codes look as they do

A world in Evo must be able to stop, travel to another computer and go on as if nothing happened. A creature must fit in a chat message. And a file from last year must still open. This page explains what those three demands did to the formats.

## Table of contents

- [A creature in a line of text](#a-creature-in-a-line-of-text)
- [A world that goes on](#a-world-that-goes-on)
- [New versions, old files](#new-versions-old-files)
- [What is built into the program](#what-is-built-into-the-program)
- [Observing a run](#observing-a-run)
- [Experiments and their numbers](#experiments-and-their-numbers)

[Evo: decisions](Evo-decisions) · [Documentation index](Home)

The longer reasons are in the [decision log](History-evo-decision-log). The formats themselves are described in the [reference](Evo-reference).

## A creature in a line of text

A code keeps one byte per gene, in letters that are safe in a web address. That makes it about 600 characters where exact numbers would take 2,300, and the creature still decides nearly as before. A checksum at the end turns a typo into a refusal, where otherwise you would get a different creature.

A code carries what belongs to a line: the brain, the role, the body, the temperament, the mutation factors and the [preferences](Evo-family-and-bonds-parents#a-taste-for-others). It carries no diligence and nothing learned in a life. A mind's code (`EVO3-`) gives its attention a scale of its own, so that it stays as precise as the other weights.

## A world that goes on

**A stored world holds the whole state, random streams included.** Only then does it go on as the original would have, tick for tick, and a test holds it to that. A creature caught in the middle of a turn keeps its rotation; a mind keeps its memory, and what it has learned from reward.

**It is text.** Every platform reads the same file, and a floating-point number is written as the digits of its bits, so nothing is rounded. A random stream is written as the words the C++ standard describes and not as a library prints it, because the libraries differ and the world of a release must open on Windows too.

**Forgetting a field must not compile.** The code that writes a world takes every structure apart by name. A member added to a creature without a place in the file is a build error and not a silent loss.

**A file that does not add up is refused.** A world with a closed energy budget is checked against its own books when it is read. Otherwise a damaged file would run on with books that can never balance again.

## New versions, old files

The rule is: *write the lowest version that can hold this world, and read every version before it.* A world that uses no new feature is therefore written byte for byte as it always was. The stored files of a release test this on every build.

To need few versions, new things are appended to lists. The genes beside the brain form one list in a fixed order: the body's four, temperament's, mutation's, then the five preferences, which are there all or not at all. A writer leaves out genes at the end that have their default value, and a reader fills in what is missing. A list that is too long, or a gene outside its range, is refused. The state of a mind works the same way: what a file lacks is read as a mind at rest. What the hand did stands on one line of names and numbers, so a new tool adds a name and no version.

Some changes go one way only:

- A world of moving bodies cannot be read as `glide`; that would drop every turn it was making. A world of gliders can go on as bodies and starts without rotation.
- A world keeps its ecology. Changing it would invent or drop a whole layer of plants and soil.
- A world can gain a [ground or seasons](Evo-decisions-world-ground), [carcasses or growth](Evo-carcasses-and-growth), and [roads or stores](Evo-roads-and-stores), but keeps those it has.
- A world can gain [bonds](Evo-family-and-bonds) and [two parents](Evo-family-and-bonds-parents), but keeps them: a world of one parent has no place for a second. It keeps its [acts](Evo-family-and-bonds-acts) too, or one file would mix two measurements.
- A reflex world can go on as a world of minds, not the other way round.

If you add something to a stored world, append it, give it a default that means "as before", and raise the version only when a file really uses it.

## What is built into the program

The four stored schools and the world of the release are compiled in from text files, in [schools](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/evo/schools) and [worlds](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/evo/worlds). A program that is moved to another folder still has them. The text stays the source, so what a release changed can be read as a difference between two files. The world is cut into pieces of 60,000 characters, because a C++ compiler need not accept a text longer than 65,536.

## Observing a run

`--observe` writes lines of JSON, one file per kind of line. Any language can read those without a library, also while the run is still going: each line is written whole and at once. A database would need a dependency and a fixed schema, for something whose shape is still being found.

- Tribes and camps are written once per simulated minute: often enough to see how a tribe fares, and the files do not grow with the ticks.
- Births, deaths and events are written each time. A family tree needs every birth.
- The world remembers who died in its last tick, because a cause of death is known only at that moment. Births need no such help: a new creature has a higher number than all before it.
- A tribe's territory is counted in squares of 8 by 8, half the distance between camps. That tells a spreading tribe from one that stays home.
- The ledger of the closed ecology is a file of its own and exists only there, so other runs write the same files as before.

## Experiments and their numbers

An experiment is a small [JSON file](Tools-evo_observe#experiments-as-files) with the options of a world, the seeds, the duration and sometimes a control. A finding can then name the file that repeats it. A control only lends its world: with other seeds or another duration, you would compare two things at once.

Results come with a 95% interval from Student's t, because there are few seeds and the normal distribution would promise too much. The size of an effect is Hedges' g. The better known Cohen's d is a quarter too large on three seeds. Runs on the same seed are *not* treated as pairs: a world that differs in one option takes another path from its first random draw, so the shared seed says nothing.

A sweep over many settings ranks them by the size of g. That puts a setting with a small but certain effect ahead of one that made a big difference by luck.
