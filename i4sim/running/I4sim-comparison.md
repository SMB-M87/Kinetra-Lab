# Two i4sim runs side by side

Does a traffic rule help, or does it only look busy? To find out, i4sim runs the same factory twice in one window: the same floor, the same orders, one setting different. The measurements of both stand between them, and you see them drift apart while you watch.

## Table of contents

- [Starting a comparison](#starting-a-comparison)
- [What you see](#what-you-see)
- [Why the difference is real](#why-the-difference-is-real)
- [What is switched off](#what-is-switched-off)
- [In the code](#in-the-code)

[i4sim](I4sim) · [Documentation index](Home)

## Starting a comparison

Press COMPARE on the toolbar, or `C`. A list hangs from the button with the settings you can compare. Choose one with the arrow keys or the pointer, and press START.

Run A is the factory as you had set it. Run B is the same factory with that one setting the other way: on if A has it off, off if A has it on. The list shows which value B gets. The settings are:

- **Steering**: the improved profile against the reciprocal one ([steering profiles](I4sim-motion#steering-profiles)).
- **Guaranteed avoidance** and **safety stop**: two ways to [keep movers apart](I4sim-safety).
- **Junction traffic** and **corridor traffic**: who may enter a narrow place ([traffic policies](I4sim-traffic)).
- **Predictive passing**: agreeing early on [who passes on which side](I4sim-passing).
- **Make way**: a parked mover that [steps aside](I4sim-stalls#make-way).

One setting at a time is a choice. If two things differ, you do not know which one made the difference. There is one exception, because guaranteed avoidance exists only under reciprocal steering: turning it on also switches B to that steering, and turning B's steering away from reciprocal also turns the guarantee off.

Both runs start at the beginning. B cannot branch off from the middle of A, because their numbers would then share a past that says nothing about the setting.

`C` again, or END, stops the comparison. B disappears and A goes on alone from where it is.

## What you see

On a wide window A is on the left and B on the right, with the measurements in a column between them. On a phone held upright A is on top and B below. A tag in the corner of each half names the settings in which the two differ, the chosen one first.

The measurements are products completed, collisions, contact ticks, safety stops and the percentage of time spent waiting. They are refreshed twice per second, and the better value is the brighter one. On a phone narrower than 350 pixels the waiting percentage is left out.

There is one clock. Pause, a single tick, the speed and a restart act on both runs. The halves also move together: drag or zoom one, and the other follows, so you always look at the same part of the floor.

You can break things while comparing. Click a mover, a producer or an aisle in A, and what you do to it happens in B at the same tick. That is often the more interesting question: which of the two settings copes better with a broken mover?

## Why the difference is real

Two runs in one window are worth something only if they do not disturb each other. In i4sim they cannot, because a simulation keeps everything it knows inside itself and shares nothing. A test checks it: two runs side by side give exactly the same result as the two runs each on their own.

They also stay on the same tick. In every frame A computes its ticks first, and then B is brought to the same tick number. If your computer cannot keep up, both get slower together.

If you change another setting in the debug menu, both runs get it, and the one difference stays.

## What is switched off

- **Clicking in B**, and sending a mover somewhere with Shift in either half. A goal of your own could only be given to one of them, and then the runs would differ in more than the setting.
- **The report and the recovery panel.** The numbers are on screen already.
- **The agent channel** has no comparison, because it has no window.

Comparing several settings at once does not exist. To compare many variants over many seeds, and to know whether a difference is more than luck, use an [experiment](I4sim-tests-experiments).

## In the code

`ComparedRun` ([compare.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/control/compare.h)) owns run B. The function `compared` takes A's settings and a choice and returns B's; it turns exactly that one. B is built by the same function that a restart uses, so everything else is equal by construction.

`ComparedRun::follow` carries A's speed, pause, systems and settings over to B, and builds B anew after a restart. `ComparedRun::mirror` hands B each disruption just before the tick at which A had it, and leaves out one whose mover, station or aisle B does not have. The splitting of the window and the stepping in lockstep are [shared Lab code](Labs#shared-lab-code), which other labs can use as well.

To add a setting to the list, add a `CompareChoice` and give it its entry in `compare_choices`, `compared`, `compare_name` and `compare_value`, and a card. [Changing i4sim](I4sim-changing) has the full table.
