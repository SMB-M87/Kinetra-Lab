# How Evo finds the moments worth showing

A run of Evo has thousands of small moments, and few are worth a look. Whoever wants to point a camera at the best one must know where it happened, to whom, and how much it matters. The world itself does not say: it records that a tribe found fire, not where or by whom. This page explains the part that works this out by watching the world from outside, and what a user of it must keep to.

## Table of contents

- [From an event to a story](#from-an-event-to-a-story)
- [Which moment matters most](#which-moment-matters-most)
- [Where it happened, and to whom](#where-it-happened-and-to-whom)
- [What it cannot know](#what-it-cannot-know)
- [Invariants and contracts](#invariants-and-contracts)
- [Adding a kind of story](#adding-a-kind-of-story)

[How the code is laid out](Evo-structure) · [Evo](Evo) · [Documentation index](Home)

## From an event to a story

After every tick, the watcher compares the world with what it remembers of one tick earlier. Everything that happened becomes a *story*: each new line of the [chronicle](Evo-settling), each birth, each death by hunger, age or a hunter, and each [line that was sent in](Evo-schools-and-duels-world#send-a-creature-of-your-own). A hunter that leaves at dawn is no story.

A story has a place, a kind and a score. Where the world allows it, it also has a *subject*, the creature it is about, and an *other*: the prey of a catch, or the parent of a newborn. A child of [two parents](Evo-family-and-bonds-parents) also has a *second*, its other parent.

The code is `Stories` in [stories.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/stories.h). It needs no window. [CINEMA](Evo-playing-cinema) uses it to choose what the camera films.

## Which moment matters most

A birth in a large tribe happens all the time; the first fire happens once. So a score starts from the *drama* of its kind and then looks at what came before.

| Kind of story | Drama |
| --- | --- |
| The night takes a tribe's last grazer | 10 |
| A craft found, a place in sight for the first time | 8 |
| A creature caught | 7 |
| The first stone brought across the river | 6 |
| Something built, a store included | 5 |
| A camp founded, a birth, a line sent in | 4 |
| A fire lit, a fire gone out, a tribe without fire at nightfall | 3 |
| A camp left, a tribe with fire at nightfall, a death of old age | 2 |
| A death by hunger | 1 |

- **What is common counts less.** The drama is divided by one plus the number of stories of that kind in the last 300 seconds.
- **It doubles for a first time**, for a creature the user has named, and for a dead or caught creature that had five children or more. These add up: all three make it eight times as high. A line sent in always counts as named.
- **It fades.** The score drops evenly to zero in 10 seconds, and then the story is forgotten.

"First" is counted for each craft and each place, because a second craft is a first time of its own. Rarity is counted for the kind as a whole: a second craft is no rarer a sight than the first.

Hunger stands low and birth higher on purpose. With hunger at 3 and birth at 2, starving creatures won four of every five stretches of ten seconds in a large world with 48 founders. A newborn can also be followed afterwards, and the dead cannot.

## Where it happened, and to whom

A tribe can have several camps, so its number does not give a place. The event belongs to the camp whose state changed in that tick: the one that has a fire now and had none before. When a tribe dies out, its camps go in the same tick. The world keeps them until the next one (`World::camps_left()`), so what the tribe did last is still told at the right camp.

A subject is named only when the world gives enough to go on:

- **Named:** who founded a camp, who brought the first stone across, who first saw a place, who died or was born. If the tribe died out in the tick of its crossing, the crossing names nobody.
- **Place only:** who lit a fire or raised a building. The world does not record it.
- **Named when it is certain: who found a craft.** Creatures near a fire learn from it in the same tick, so several can know the craft at once. The finder is the first that learned it there, unless somebody else could have started it: your hand, or a creature that already knew how.

## What it cannot know

**The hunter of a catch can be a guess.** When several hunters eat in one tick, the world records how many each ate, not whom. The nearest one is taken. In crowds of 60 grazers and 20 hunters that was wrong in 2 of 1,200 catches, and in up to 10 of about 3,300 to 4,800 where creatures also breed. The place is the prey's, so it is right either way. Such a story is marked `guessed`: do not state its hunter as a fact.

**What nobody saw is not told.** A creature set down between two ticks can die in its first one, before its place was known. Its death gives no story, though it does count for "first" and for rarity.

## Invariants and contracts

- **Watching changes nothing.** `observe()` gets the world as `const`, and a watched world stores the same text as an unwatched one.
- **Call `observe()` after every tick**, also when one frame runs several. The first call only looks and tells nothing; after a gap it does so again. When it begins in the middle of a run, it reads from the chronicle and the counts what has already happened, so that a second fire is not called the first.
- **Call `clear()` at every restart and after loading a world.** A different seed, clock or chronicle is noticed, but two worlds of one seed can look alike.
- **`subject` may be missing or dead.** Show `place` then. For a catch, the subject is the hunter and `other` the prey. For a birth, the subject is the newborn.
- **`tick` is when it happened, `told_at` the tick at which it is first told.** An event of the chronicle is told one tick later, a birth or a death at once. To find the same story in a second run, ask `Director::told()` at `told_at`; a story one tick off is another story.
- **One moment can give two stories.** A tribe's last grazer caught at night is both a catch and the end of that tribe.
- **`best()` returns the story with the highest score at a given tick**, the newest of equals, or nothing when all have faded. It points into the list of recent stories, so do not keep it past the next `observe()`.
- **The cost is about one hundredth of a tick or less**, because it remembers only a few facts for each creature. Every fact added there is paid for in every tick.

## Adding a kind of story

Add a value to `StoryKind` before `count`, which is not a kind but their number, and a row with its drama and its name in `rules` in [stories.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/stories.cpp). Without the row the code does not compile.

A new event of the chronicle, an `EventKind`, does not compile either until it has a story. Give it its kind in `story_of()`, and in `Moment::scenes()` a function that finds its place by comparing the two ticks. Go through `camps_of()`, which also gives the camps a tribe has just left.

Each kind also needs its sentence for the [caption](Evo-playing-cinema#what-a-caption-says), in `caption_lines()`.
