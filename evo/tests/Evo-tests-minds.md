# Testing Evo's brains and schools

You cannot write a test that says "this creature is clever". You can test that a brain computes what it should, that a school lowers its errors, and that adding memory to a brain leaves the old decisions exactly as they were. This page tells which of those promises the tests keep, and how.

## Table of contents

- [Senses](#senses)
- [A reflex brain](#a-reflex-brain)
- [From reflex to mind](#from-reflex-to-mind)
- [Attention](#attention)
- [Reward](#reward)
- [Schools](#schools)
- [Habitat schools](#habitat-schools)
- [Calls and handicaps](#calls-and-handicaps)

[Evo: tests](Evo-tests) · [Documentation index](Home)

## Senses

A creature sees the world from its own body, in sectors. The clearest test turns and moves a whole scene: the senses must stay the same. Others hold that a neighbor counts by the *gap* between the bodies, and that the loudest call is heard from beyond sight.

The senses go through an index that finds neighbors fast. In a crowd of 400 with hunters and rocks, what each creature senses through the index is compared with a plain search among all, bit for bit, at twelve decisions ([crowd_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/crowd_tests.cpp)).

## A reflex brain

Its action stays within bounds, learning lowers its error and leaves the call alone, and a random brain follows its seed. In the meadow, imitation spreads foraging among random brains, and the brain a creature was *born* with stays untouched. The files are [brain_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/brain_tests.cpp) and [world_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/world_tests.cpp).

## From reflex to mind

A mind has memory, attention and reward. The promise is that a reflex brain can become one *without changing*. [mind_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/mind_tests.cpp) holds it from three sides:

- a converted brain decides as before on 500 random inputs, bit for bit, also with objects near;
- teaching the converted mind is teaching the reflex brain it came from;
- a whole world of converted minds, without births, lives exactly as the reflex world did.

Then comes what is new. A unit with a long time constant keeps a creature turning toward food that is out of sight, for more than ten decisions, where the reflex brain stops at once. In the other direction, a mind is refused in a world of reflex brains.

## Attention

A mind chooses which nearby object to heed. The tests check the parts, and then one situation that shows the point: a mind whose attention favors hunters turns from its food to a hunter coming up behind it.

The parts are that a creature and a teacher in the same scene get the same list of objects, nearest first; that the weights add up to one; and that an empty list gives a clean zero and not a division by it. School moves the attention genes along the true gradient, which the test finds by measuring the error at small differences. A life leaves those genes alone.

With `--school-debug-layers`, the lesson also says which object the teacher was avoiding. This extra lesson may move only the attention and nothing else.

## Reward

One step of learning is compared with the formula. Then comes behavior: a mind that is rewarded at each meal for turning left turns left more after every meal, and without reward it does not.

Two promises need care. Learning stays in the life, so a child starts from its parent's *born* brain. And a world with reward, stored in the middle of a life, goes on tick for tick, with everything it was learning.

## Schools

A school records lessons by watching other labs ([school_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/school_tests.cpp)). Each Demo scenario, i4sim showcase and floor and Dotio difficulty must give lessons, within range, and the same ones a second time. Subjects are drawn by weight and not by their number of lessons.

Lessons depend on the other labs, so no test pins them. What is tested is a relation:

- a pupil of Demo imitates, and then forages better than before;
- a pupil of Dotio ends below the error of always answering zero;
- a pupil of i4sim beats zero on the floors it was taught.

Options that are off must be *completely* off: with one cell, or without the debug layers, the founder's code is the same to the byte. The flocking teacher does have a recorded fingerprint, because its rules do not come from another lab.

Schools run on a thread. Two runs of one seed at once give the same founders, however the threads interleave. On the web page, which has no threads, the same work is done at once when it is asked for ([school_run_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/school_run_tests.cpp)).

## Habitat schools

Here the teacher is evolution. A class must be repeatable and must choose the right graduate: the living grazer with the most children, the oldest of equals. An exam is tested with two creatures whose result is known beforehand: one that walks beats one that sits still ([graduates_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/graduates_tests.cpp)).

A school's record reads back as written, also with Windows line ends, and thirteen kinds of damage are refused with a reason.

The stored schools themselves must have eight examined graduates each. As a whole, a school must win more than half its duels and eat more than its pupils did. That is a low bar on purpose, and one graduate may fail: how good a school is, is [measured](Evo-findings-schools#habitat-schools).

## Calls and handicaps

A deaf creature feels nothing beside a neighbor that hears the same caller. A mute one makes no call and pays for none. Both handicaps stay with a line through births and rescues. What calls are worth is [measured](Evo-findings-calls), not asserted.

Not covered: how well a whole curriculum teaches. The curriculum is large and slow to hold, so it is watched and not asserted.
