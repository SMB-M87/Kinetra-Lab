# Demo's scenes turned, moved and reordered

Four agents pass each other in a corridor from left to right. Turn the scene a quarter and they do so from top to bottom, but otherwise nothing should be different. You do not need to know how such a scene *ought* to go to test that. This page tells which of these comparisons Demo makes, and the one scene that fails them.

## Table of contents

- [What is compared](#what-is-compared)
- [What holds and what does not](#what-holds-and-what-does-not)
- [Far from home](#far-from-home)
- [Everything twice as large](#everything-twice-as-large)

[Demo's tests](Demo-tests) · [Demo](Demo) · [Documentation index](Home)

## What is compared

`metamorphic_tests.cpp` builds four small scenes: two agents head-on, a column, a crossing and a doorway. It runs each as it is, and then changed in one of three ways:

- **turned** by a quarter, a half or three quarters;
- **moved** by a number of whole [chunks](Demo-streaming#pieces-of-terrain), up to thousands;
- **reordered**, with the agents added in reverse order.

Two runs count as the same if every agent arrives within 6 ticks (a twentieth of a second) of its counterpart, the same agreements about [passing](Demo-tick#passing) are made, and the closest two agents came to each other is equal within 0.02 units. The scenes run under both ways of avoiding.

What such [relations](Tools-bench#metamorphic-relations) are in general, and what the other labs do with them, is with the experiment tool.

## What holds and what does not

| Change | Reciprocal avoidance | Legacy avoidance |
| --- | --- | --- |
| Turned | All four scenes, within 0.003 units of the turned path | All but the doorway |
| Moved | All four, equal to the last bit | All four, equal to the last bit |
| Reordered | All four | All but the doorway |

The doorway under legacy avoidance is the exception. Six agents push each other in front of the opening, and the tiniest difference in who is handled first decides who goes through first. After a turn, arrivals differ by up to 425 ticks, more than three seconds. In reverse order it is only 8 ticks, but that is still more than allowed.

This is a real property of the old way of avoiding and not a mistake in the test. So it is not hidden: these cases have a name that begins with `finding:` and are marked as expected to fail. If one starts to pass, the test says so.

Only short scenes are compared. In long runs, with whole showcases, a turn is not possible yet: the experiments would have to turn the script of a showcase along.

## Far from home

A scene that lies 1,024 chunks away gives exactly the same run as at home, to the last bit. That is because Demo always computes [close to zero](Demo-streaming#walking-very-far): it subtracts the corner of the chunk first. Without that, the coordinates would be so large that their steps become coarse, 1/256 of a unit at 32,768 units, and agents arrive too late.

In Terrain itself you cannot simply move a scene, because the place decides what the terrain looks like. There the test does something else. It sends the player to the same distant spot along two ways: at once, and with two stops at which the origin moves. Once there, both have to have the same rocks and the same agents, and go on in exactly the same way.

## Everything twice as large

If you multiply every length and speed in a scene by a power of two, a computer does not have to round anything. So the larger scene has to be an exact copy: every position times that factor, every angle and every agreement unchanged.

The test does this at a quarter, at 8 and at 1,024 times the size, with agents that are round and with a mixture of circles, boxes and pentagons. It finds one kind of mistake with certainty: a length in the code that is written as a bare number and forgets to grow. `length_scale` is the factor by which `Simulation` multiplies its lengths. If you add a length, multiply it as well.

The built-in scenes and the generated terrain do not scale. Neither do tolerances against rounding, because Kinetra derives those from the numbers it compares.
