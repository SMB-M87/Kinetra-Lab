# Evo redesign, proposal B: Village

A band of creatures walks onto an empty meadow, and you help them become a village: the first fire before the first night, then huts, a field, a cart, up to a mine. The ladder of crafts that Evo already has becomes the goal you can see at the top of the screen, and the night, when hunters come, the pressure. Evolution stays under the surface: who works hard, and what a tribe knows, is passed on to the children. A proposal of [issue 945](https://github.com/SMB-M87/Kinetra-Lab/issues/945); [A: Lineage](redesign-a-lineage.md) and [C: Proving ground](redesign-c-proving-ground.md) are the others.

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

Help a tribe climb from its first fire to a mine: you drop wood, stone and food, the ladder of crafts at the top is the goal, and at night only the fire's light keeps the hunters off.

## The first minute

![B: eight orange creatures walk in from the left edge; one camp has just been founded with two wood and one stone on its pile; the hand drops stones near the pointer; the ladder of seven crafts at the top has FIRE as the next step; a clock says night comes in 1:10](../../../docs/media/2026-12-18-evo-b-first-minute.png)

*The mockup's notes are the pale box; everything else is what the window shows.*

| | |
| --- | --- |
| **You see** | A band of eight walks in from the edge of an empty meadow with trees and stones. One picks up wood, carries it (you see the piece above it), and with full hands founds a camp: a ring with a pile. CAMP FOUNDED floats above it, and under it what the fire still needs: WOOD 2/3, STONE 1/3. |
| **You do** | Right-click drops WOOD, STONE or FOOD near the pointer, three charges each that refill slowly. The band carries what you drop to the camp. |
| **The goal** | The ladder at the top: FIRE is next. The clock at the top right says NIGHT IN 1:10: at night the hunters come, and only the fire's light keeps them off. The first fire, caught after a few tries, is the first minute's moment. |

## After ten minutes

![B: at night two orange camps with huts, a field and fires light the dark; a cart is on the road between them; a blue rival tribe has its own camp; red hunters wait at the edge of the light; the ladder shows FIRE, HUT and FIELD done and CART in progress](../../../docs/media/2026-12-18-evo-b-ten-minutes.png)

| | |
| --- | --- |
| **You see** | Night 4. Two camps of your tribe with huts and fires, a field, a cart on the road between them; a rival tribe in blue to the right. Hunters wait at the edge of the light. Each first of a craft floats above where it happened (FIRST FIELD, A CART!) instead of in a side panel. |
| **You do** | Keep the fires fed before the night, give stone where a hut waits, feed a camp that lost its field; and decide whether the rival tribe is a neighbor or a threat (a later tool: send them a drought). |
| **The goal** | The ladder: FIRE, HUT and FIELD done, CART at 60 percent, then KILN, ENGINE and MINE. |

## How a run ends

- **The mine stands:** the end screen shows the ladder with the time per step, and AGAIN on another map.
- **Your tribe dies out:** an end screen with how far it climbed, and TRY AGAIN.
- The launcher's Evo page has a card per map: an open meadow, a meadow with a rival tribe, a rift where the stone is on the other side.

## Against the user's constraints

| Constraint (discussion #930, issue 945) | Here |
| --- | --- |
| Everything happens on screen | Carrying, founding, building and the fire's light are drawn in the world; the chronicle becomes labels where things happen |
| No AT SCHOOL or loading phase that explains nothing | The band walks in at once: founders come compiled in, as the release's open world does today |
| Training agents dropped, or shown so it lands | Dropped: no school, no brains on screen. Know-how spreads visibly at the fire (a creature in its light learns what the camp has made); diligence is inherited |
| Keep the intrigue: things move, you can act | The tribe works by itself; you steer it only through what you drop |

## From today's Evo

| Stays | Goes | New |
| --- | --- | --- |
| Settling in full: camps, piles, fire, the seven crafts, know-how at the fire, diligence; hunters; the hand's FOOD, STONE and FIRE | The schools and AT SCHOOL, the census and flows panels, the chronicle panel, the LEARN page; worlds without settling | Night and day (hunters by night); the ladder as the goal at the top; WOOD for the hand; hand charges; labels in the world for each first; trees and stones as drawn sources; the end screens |

## Cost and risk

- **Cost:** medium. Settling exists and is measured; the new rules are the night and WOOD, the rest is presentation.
- **Risk:** the crafts take long today (the release's world found no hut in ten minutes, [findings](../findings.md#the-world-of-the-release)); the pace needs tuning, so a newcomer reaches HUT in the first ten minutes.
- **Risk:** of the three, this is the most like a known genre (a village builder); the creatures' own minds matter less than in A or C.

## First buildable step

Start Evo as SETTLERS with stored founders, no school, a band walking in from the edge; draw the ladder of crafts at the top with the next step lit and what it needs. Nothing else changes yet.
