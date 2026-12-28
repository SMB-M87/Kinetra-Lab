# Schools and duels in Evo

Most worlds in Evo do not start with creatures that know nothing. Their founders have been to school. There are two very different kinds of school: in one a creature copies a teacher, in the other there is no teacher and whole generations live and die until something good comes out. This page explains both, and how you can take one creature out of a world, share it, and let it compete.

## Table of contents

- [Two kinds of school](#two-kinds-of-school)
- [The labs' schools](#the-labs-schools)
- [Codes, duels and tournaments](#codes-duels-and-tournaments)
- [Habitat schools](#habitat-schools)
- [The exam](#the-exam)
- [The stored schools](#the-stored-schools)
- [Habitat schools and the world of the release](#habitat-schools-and-the-world-of-the-release)

[Evo](Evo) · [Parent guide](Labs) · [Documentation index](Home)

Subpages: [Learning from the labs](Evo-schools-and-duels-teachers) · [The world of the release](Evo-schools-and-duels-world)

## Two kinds of school

```mermaid
flowchart LR
    Random["A random brain"] -->|copies a teacher| Pupil
    Pupil -->|founds a world| Class["15 minutes of evolution"]
    Class -->|most children| Graduate
    Graduate -->|founds| World["The world of the release"]
```

*Takeaway:* a lab's school makes a *pupil* by imitation; a habitat's school makes a *graduate* by evolution, starting from pupils.

A pupil is ready in seconds and can walk toward a point. A graduate comes from twenty or so generations that had to live from that skill.

## The labs' schools

The other labs in this repository, Demo, Dotio and i4sim, have moving characters whose behavior was written by hand. A lab's school watches them and trains a brain to do the same. The founders of a new world in the lab's own program are such pupils, one tribe for each lab. [Learning from the labs](Evo-schools-and-duels-teachers) tells how.

## Codes, duels and tournaments

A creature fits in a chat message. `--code` ends a run by printing the living creature with the most children as a line of about 600 characters that starts with `EVO1-`. It holds the brain, whether it is a grazer or a hunter, and a check that catches typing errors. Codes that start with `EVO2-` also carry a body or temperament that is not the ordinary one, and `EVO3-` a [mind](Evo-minds), which takes about 1,260 characters. `EVO4-` is for a grazer with a [taste for others](Evo-family-and-bonds-parents#a-taste-for-others), whatever its brain.

Each gene is rounded to one byte. A creature read from a code therefore decides almost, but not exactly, as the original did, and gives the same code again.

**A duel** answers which of two creatures is the better one. `--duel A B` founds a meadow with 24 exact copies of each, or 8 if it is a hunter. There is no school and nobody walks in later, so a line that dies out has lost. After the given time the side with more living creatures, compared with how many it started with, wins. You can watch a duel in the window as well.

**A tournament** (`--tournament A B C …`) lets three or more grazers all meet each other. Each pair duels twice on the same seed with sides swapped. A win is worth three points, a draw one.

One duel proves little. Even two copies of the same brain produce a winner, decided by the seed. Repeat a duel on several seeds, and keep an unchanged twin beside a changed one, before you believe the outcome.

## Habitat schools

A maze has nobody to imitate, so its school is evolution in the maze itself. A *class* is one run of the [habitat](Evo-habitats) on one seed, for 900 simulated seconds, founded by that seed's pupils of the labs. Its *graduate* is the living grazer with the most children at the end; the oldest wins a tie. A school is eight classes, of seeds 1 to 8.

You hold one with `--habitat maze --hold-school FILE`, which writes the school's *record*: a text file with the course and one line for each graduate, its results and its code.

## The exam

Did those generations gain anything? Each graduate is examined against the pupil its own line began as, on three seeds that no class ran on:

- two duels of 600 seconds on each seed, once from each side;
- a foraging test of 60 seconds, each creature alone, counting the food it eats.

Both take the exam as their codes describe them, because the code is what a later world will be founded from. The code for classes and exams is in [graduates.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/graduates.h), for duels and foraging in [trials.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/trials.h).

## The stored schools

Holding the four schools takes minutes, so a release does it once. The records of the meadow, the maze, the rift and the open world are in [schools/](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/schools) and are compiled into the program. That is how the launcher can start a world at once. `--stored-schools` prints them, and the [findings](Evo-findings) discuss them.

Two things to know:

- The open world's classes run without [settling](Evo-settling). Know-how and diligence do not fit in a code, so a class could not pass them on.
- The records do not notice when you change the rules of the meadow. No test says that the graduates were trained under older rules. The build target `kinetra_evo_hold_schools` holds all four again.

## Habitat schools and the world of the release

The 32 graduates of the four schools found one world together, which each release stores. [The world of the release](Evo-schools-and-duels-world) tells how it is made and carried on.
