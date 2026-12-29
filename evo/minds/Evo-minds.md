# Evo's brains with memory, and learning while alive

Most creatures in Evo act on what they sense right now. When food disappears behind a rock, they have already forgotten it. This page is about the ones that can do more: brains with a memory, that choose what to pay attention to and learn from what turned out well, and creatures that copy a neighbor or learn by trying. All of it is optional and off by default.

## Table of contents

- [Learning within a lifetime](#learning-within-a-lifetime)
- [Memory: minds](#memory-minds)
- [Attention](#attention)
- [Reward](#reward)
- [Using minds](#using-minds)
- [Invariants](#invariants)

[Evo](Evo) · [Parent guide](Labs) · [Documentation index](Home)

## Learning within a lifetime

Evolution changes a family over generations. Can a single creature also get better during its own life? Evo has two simple ways.

**Copying a neighbor** (`--imitation`). At each decision a creature looks at the best-fed creature of its own kind within sight. If that one holds more energy than it does, it takes a small step toward deciding the same way in the same situation. It is what a pupil does at [school](Evo-schools-and-duels-teachers), with a neighbor for a teacher.

**Learning by trying** (`--experience`). About one decision in four, or as often as its curiosity says, a creature varies its move a little. If it catches food or prey while doing so, it takes a step toward doing that again.

What a creature learns dies with it. It decides with its *learned* brain, but a child inherits the brain its parent was *born* with, plus mutations. That keeps the two apart, so you can measure what learning adds and what evolution adds. A creature code and a stored generation hold the born brain too. Imitation turned out to help beginners and not experts ([findings](Evo-findings)).

## Memory: minds

The usual brain is a *reflex* brain: 32 senses feed 12 hidden units, which feed 3 outputs, and nothing is kept from one decision to the next. A *mind* has the same shape, but its hidden units leak instead of jump. Each one moves only part of the way toward its new value.

How big that part is differs per unit and is inherited, as a *time constant* from 1 to 64 decisions. At 1 a unit follows at once, like a reflex. At 64 it still carries traces of what was sensed several seconds ago. So a creature can keep heading for food that went out of sight.

```mermaid
flowchart LR
    Senses["32 senses"] --> Units["12 leaky units"]
    Mood["Its temperament"] --> Units
    Objects["4 nearest objects"] --> Attention
    Senses --> Attention
    Attention --> Units
    Units -->|a moment ago| Units
    Units --> Outputs["forward, left, call"]
    Units --> Critic
    Critic -->|adjusts| Outputs
```

*Takeaway:* a mind is a reflex brain with three extra inputs: its own previous state, its temperament, and what it pays attention to.

A mind has 919 genes against 435 for a reflex brain. In a formula, each unit's state `y` becomes `(1 − a)·y + a·input`, with `a` one over its time constant. The model follows Beer's work on minimal cognition.

## Attention

A reflex brain knows the nearest thing in each direction, but not what it is. A mind also gets a list of the four objects nearest to it: food, creatures of its own tribe, strangers, hunters and burning fires, each with its direction, its nearness and how fast it approaches.

It cannot study all four. From its senses it forms a question, compares that with each object, and gives each a weight; the weights add up to one. What reaches the hidden units is the weighted mix. In effect the brain chooses what to look at, and which question it asks is up to evolution. Empty places on the list weigh nothing, and a mind that shuns everything on it looks at none of it.

## Reward

With `--reward X` a mind also learns during its life from what turned out well. Food counts for 1, a child for 1, and the warmth of a fire for 0.1 per second.

A second small part of the brain, the *critic*, learns to predict how well things are going. When a moment turns out better than predicted, whatever the creature was just doing is strengthened; when worse, it is weakened. This resembles the role dopamine plays in animals, and is known as temporal-difference learning. `X` sets the size of the steps. When you select such a creature, its brain panel flashes green for a pleasant surprise and red for an unpleasant one.

Like all learning in a life, this is not inherited. A child starts with its parent's born brain and a critic that knows nothing. The arithmetic is in `Brain::reinforce()` in [brain.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/brain.h).

## Using minds

`--brain-kind mind` makes every brain of a world a mind; a world never mixes the two. Any reflex brain can be turned into one that decides *exactly* the same, with every time constant 1 and all new weights zero. The founders of such a world start that way, whether they are stored graduates or random brains. Only pupils of the labs' schools are taught as minds from the start, attention included. The memory itself, the time constants and the links from a unit's past, comes from mutation alone.

A stored world of reflex brains can go on as a world of minds. The other way round is not possible: a mind can only live among minds, so a duel between a mind and a reflex brain becomes one of minds.

On eight seeds of two simulated hours, minds [did no better than reflex brains](Evo-findings-options#minds). Converted minds left fewer grazers in peace, and with hunters both converted and taught minds ate less on most seeds. That is why reflex brains are the default.

## Invariants

- **A world of reflex brains is untouched by all this.** Its files, codes and random draws are what they were before minds existed.
- **A converted mind decides as its reflex brain did, bit for bit.** Its sums add the old terms first, in the old order, and only then the new ones, which are zero.
- **Learning in a life leaves attention alone.** Imitation and experience change only the weights of senses, temperament and outputs.
- **A mind's state belongs to the creature, not to its brain.** It starts at rest at birth. A stored world keeps it; a creature code and a stored generation do not.
