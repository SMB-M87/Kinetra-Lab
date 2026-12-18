# Evo redesign, proposal A: Lineage

One creature is yours, and you keep its family alive. You follow it from the first second, feed it, shelter it, and watch its children, grandchildren and their branches spread or die out, until your line holds the whole meadow or is gone. Evolution is what you see in your family: every child differs a little from its parent, and the branches that last are the ones that differ well. A proposal of [issue 945](https://github.com/SMB-M87/Kinetra-Lab/issues/945); [B: Village](redesign-b-village.md) and [C: Proving ground](redesign-c-proving-ground.md) are the others.

## Table of contents

- [In one line](#in-one-line)
- [The first minute](#the-first-minute)
- [After ten minutes](#after-ten-minutes)
- [How a run ends](#how-a-run-ends)
- [Against the user's constraints](#against-the-users-constraints)
- [From today's Evo](#from-todays-evo)
- [Cost and risk](#cost-and-risk)
- [First buildable step](#first-buildable-step)

[Evo](../README.md) · [Parent guide](../../README.md) · [Documentation index](../../../docs/README.md)

## In one line

Follow one creature and keep its family alive: you feed and shelter it, its children differ a little, and you see which branches of your family tree last until your line holds the meadow.

## The first minute

![A: the meadow opens on Ada, a gold creature with an energy ring; Bo, her child, was just born beside her; the hand drops food near the pointer; a hunter comes in from the right edge](../../../docs/media/2026-12-18-evo-a-first-minute.png)

*The mockup's notes are the pale box; everything else is what the window shows.*

| | |
| --- | --- |
| **You see** | The meadow at once, zoomed in on one gold creature with a name, ADA, in the middle. Around her a ring that fills as she eats; other creatures of other colors graze around her. No school, no loading, no menu in the way. |
| **You do** | Right-click drops a handful of food (the hand has three charges that refill slowly, so a drop is a choice). Ada finds it, the ring fills, and at full she splits: BO, her child, pops out beside her with a dotted line to her, and her family strip at the bottom left gets a second portrait. |
| **The goal** | KEEP ADA'S LINE ALIVE, at the top. Around 0:40 the first hunter walks in from an edge, announced where it enters: now SHELTER (a bush your creatures hide in) matters. |

## After ten minutes

![A: Ada's line in gold holds 55 percent of the meadow, a blue and a green line the rest; the family tree at the bottom left shows the branches that lasted in gold and the dead ones in gray; one descendant is labelled with how it differs from Ada](../../../docs/media/2026-12-18-evo-a-ten-minutes.png)

| | |
| --- | --- |
| **You see** | The camera has zoomed out with your line: forty-odd gold creatures in generation 11, in two groups, beside a blue and a green line. The bar at the top is the share of the meadow per line. The family tree at the bottom left shows which branches lasted (gold) and which died out (gray). A click on any of yours names how it differs from Ada: "KAI, GEN 11: SMALLER AND FASTER THAN ADA". |
| **You do** | Keep spending the hand: food where your line is thin, shelter where hunters roam, and HUNTERS set on a rival line, a choice with a cost, since hunters eat yours too. Events come with a countdown (DROUGHT IN 0:20), so you can prepare. |
| **The goal** | HOLD THE WHOLE MEADOW: your line alone. |

## How a run ends

- **Your line holds the meadow:** a short end screen with the tree, the number of generations and the time, and AGAIN on a new meadow.
- **Your last creature dies:** "Ada's line lasted 7 generations and 9:42", with TRY AGAIN, and the tree of what it was.
- The launcher's Evo page has a card per meadow (calm, with hunters, a maze, a rift that opens), each harder than the last.

## Against the user's constraints

| Constraint (discussion #930, issue 945) | Here |
| --- | --- |
| Everything happens on screen | Birth is a visible split with a line to the parent; death a fading body; the tree and the share bar grow while you watch |
| No AT SCHOOL or loading phase that explains nothing | The meadow starts at once: founders come compiled in, as the release's open world does today |
| Training agents dropped, or shown so it lands | Dropped as a word: no school, no brains on screen unless asked. What is shown is inheritance: a child like its parent, a little different, and the tree of who lasted |
| Keep the intrigue: things move, you can act | Every creature still moves by its own brain; the hand acts on them all the time |

## From today's Evo

| Stays | Goes | New |
| --- | --- | --- |
| The world's rules: eating, energy, breeding by mutation, hunters, rocks, the habitats; the hand's FOOD and HUNTERS; following a creature and naming it; the brain panel, behind a click | The schools and AT SCHOOL at a start, the census and flows panels, the chronicle, the LEARN page; settling and the crafts are left out of this mode | Your creature and your line (by its `parent` number, already stored); the family strip and tree; the share bar; hand charges; SHELTER; the end screens; event countdowns |

## Cost and risk

- **Cost:** medium. The rules stay; the work is presentation (strip, tree, bar, end screens) and two small rules (hand charges, SHELTER).
- **Risk:** a line can die in the first minute through bad luck; the first meadow must be forgiving (fewer hunters, more food near the start) so a newcomer sees at least one child before a loss.
- **Risk:** "how it differs" must name real, measured differences (body size and speed are genes today; a brain's habits are not easily named).

## First buildable step

Start Evo on the meadow with stored founders, no school; pick the first grazer as yours, name it, follow it, and draw its energy ring and its family strip. Nothing else changes yet.
