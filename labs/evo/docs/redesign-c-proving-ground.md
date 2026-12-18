# Evo redesign, proposal C: Proving ground

Evolution itself is what you watch, made into a puzzle. Each season a dozen creatures leave their den to reach food across a stream; only those that eat have children, so the next season is made of the ones that made it. In the first season they wander; by season 18 they run straight for the safe ford. You set the obstacles, and the creatures solve them over the seasons. This is "training agents" shown so that it lands: no school, but learning you can see. A proposal of [issue 945](https://github.com/SMB-M87/Kinetra-Lab/issues/945); [A: Lineage](redesign-a-lineage.md) and [B: Village](redesign-b-village.md) are the others.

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

Watch evolution solve your puzzle: each season creatures try to cross a stream to food, only those who eat have children, and you place rocks and hunters while they learn to get past them.

## The first minute

![C: season 1, twelve creatures leave the den at the left; their trails wander, two cross a ford of the stream and reach the food on the far bank; the counter says crossed 2 of 12; challenge 1 is ten across in one season](../../../docs/media/2026-12-18-evo-c-first-minute.png)

*The mockup's notes are the pale box; everything else is what the window shows.*

| | |
| --- | --- |
| **You see** | SEASON 1, 0:30 on the clock. Twelve creatures of three colors leave a den at the left. Each draws its trail. Most wander, bump into rocks, or stop at the water; two find a ford and reach the food on the far bank, and a ring marks them: ATE, 2 CHILDREN NEXT SEASON. |
| **You do** | Watch the first season; between seasons, place a ROCK, move FOOD or set a HUNTER. Clicking a creature shows its trail and its parent. |
| **The goal** | CHALLENGE 1 OF 8 at the top right: TEN ACROSS IN ONE SEASON. The graph at the bottom left gets one bar per season. |

## After ten minutes

![C: season 18, nearly all creatures are orange and run straight to the upper ford around a wall the player placed, away from a hunter at the middle ford; gray trails of season 1 show how they wandered; the bar graph of crossers per season rises, with a dip where the hunter was placed](../../../docs/media/2026-12-18-evo-c-ten-minutes.png)

| | |
| --- | --- |
| **You see** | SEASON 18: eleven of twelve cross. One line, the orange, took over. Their trails run nearly straight for the upper ford, around the wall you placed, away from the hunter you set at the middle ford; season 1's trails are drawn in gray beside them. The graph shows the dip when you placed the hunter, and the climb after. |
| **You do** | Set the next obstacle and see whether they adapt, and how many seasons it takes. |
| **The goal** | Challenge 3 of 8: PAST A HUNTER AT THE FORD, nine seasons in a row. Later challenges: a maze, a ford that moves, two dens that compete for one bank. |

## How a run ends

- **A challenge is met:** a medal, and the next challenge starts from the same creatures, so what they learned carries over.
- **No one crosses for three seasons:** the line is gone; TRY AGAIN starts the challenge from new founders.
- The launcher's Evo page has a card per challenge, locked until the one before is met, or all open.

## Against the user's constraints

| Constraint (discussion #930, issue 945) | Here |
| --- | --- |
| Everything happens on screen | The trails, the ones that ate, their children at the den next season, and the gray ghost of season 1 |
| No AT SCHOOL or loading phase that explains nothing | Season 1 starts at once: founders come compiled in, as the release's open world does today |
| Training agents dropped, or shown so it lands | Shown so it lands: no school, but a population that visibly gets better at your puzzle, season by season |
| Keep the intrigue: things move, you can act | Every creature moves by its own brain; you change the course between seasons |

## From today's Evo

| Stays | Goes | New |
| --- | --- | --- |
| Brains, mutation and inheritance; hunters; rocks; the hand's FOOD and HUNTERS; following a creature | The schools and AT SCHOOL, settling and the crafts, the open world, the census, flows and chronicle panels, the LEARN page | A new habitat (den, stream, fords, far bank); seasons as a rule (children per meal, at a season's end); ROCK for the hand; trails and the ghost of season 1; the season graph; challenges and medals; the end screens |

## Cost and risk

- **Cost:** large. Seasons replace Evo's continuous life: a new rule set beside today's, with its own measurements.
- **Risk:** evolution must show progress within ten minutes (about 18 seasons of 30 s); that is a measurement to make first, on today's brains, before anything is drawn.
- **Risk:** seasons with "children per meal" are a fitness score, which Evo avoided by design ([decisions](../decisions.md)); here it is the point, and the continuous world could stay as a sandbox card.

## First buildable step

A headless measurement first: the stream habitat and the season rule in `kinetra_evo`, without a window, reporting crossers per season over 20 seasons on ten seeds. Only if they visibly improve does the window come next.
