# Three questions about Demo's crowd, measured

Three questions about Demo's crowd need more than a test. Does the outcome depend on how small a tick is? Can agents be kept from touching each other altogether? And are the numbers in the steering any good, or did somebody once pick them by feel? This page gives for each the question, the way it is measured, and the latest answer.

## Table of contents

- [Convergence](#convergence)
- [The guarantee](#the-guarantee)
- [Does the check itself work?](#does-the-check-itself-work)
- [Tuning](#tuning)

[Demo's tests](Demo-tests) · [Running Demo's experiments](Demo-tests-experiments) · [Documentation index](Home)

*Equivalent*, *not worse* and *inconclusive* have the meaning of the [gates](Tools-bench#gates) of the experiment tool. The tables per scene are in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-demo-measurements).

## Convergence

**The question.** Demo computes 120 ticks per second. If the crowd behaves differently at 240 or 480, then what you see is partly a product of the step, and not of the steering.

**How.** `convergence.json` runs every showcase and Terrain at 60, 120 and 240 ticks per second and compares each with 480. Three things have to be the same: no agents through each other, the number of contacts within 20 %, and trips per minute within 1 %.

Fewer contacts than at 480 is not good news here, and it makes the check fail just as well. A coarse tick can step over a short touch: before it they were apart, and after it they are apart again. The contact was there, but nobody saw it.

**The latest answer** (2026-12-04, thirty seeds of a minute). At 240 everything is *equivalent*. At 60 and 120 the number of contacts is *inconclusive*, and at 60 the trips per minute are too. With a hundred other seeds 120, Demo's own rate, is *equivalent* on all three. So the default is good enough, but it takes many runs to show it.

## The guarantee

**The question.** Reciprocal avoidance does its best, and its best is sometimes not enough. Kinetra can also give a [guarantee](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation): an agent may choose only a speed with which it cannot touch anybody. Does that work in Demo, and what does it cost?

**How.** `guarantee.json` runs each scene with and without. Two requirements: no contact between two agents in *any* run, and trips per minute not more than 10 % lower. Contacts with you or with falling shapes do not count, because those do not take part in the guarantee.

**A start with room.** The guarantee keeps agents apart that *are* apart. It cannot undo an overlap, and in Swarm the thirty agents begin so close together that they overlap. So Swarm has a second start: with the guarantee on, its agents begin on the same spiral, but further apart. The places they then follow are the same. A [scene file](Demo-scenes#demos-scene-file) keeps the start it was written with, so a Swarm written without the guarantee still overlaps.

**The latest answer** (2026-12-27). It passes both.

- **Contacts**: none in any of the 300 runs. Without the guarantee there were 1.88 per run on 2026-12-22.
- **Trips**: 4.9 % fewer [−5.6, −4.3]. Agents brake earlier, and that costs most where it is crowded. Swarm pays the most, 19.9 %, partly because of its wider start, and Bottleneck 11.8 %.
- **Waiting**: 6.0 seconds per run against 1.0. It has no requirement.

The switch is still off by default. It is `"geometry": {"guaranteedAvoidance": true}` in a variant.

## Does the check itself work?

A check that always says yes is worth nothing. `guarantee-mutation.json` therefore breaks the guarantee on purpose, in two ways:

- `drop_hard_constraint` forgets the most important limit in each calculation;
- `minimax_relaxation` gives up the hard limits when nothing fits, as if they were ordinary ones.

**What is measured.** Counting contacts is too coarse for this. With a fault, agents come closer than they should, but they seldom really touch. The guarantee promises more than not touching: two agents always keep a small gap, the clearance, of 0.05 units. So the check measures how much of that gap is missing at the worst moment of a run, `clearance_shortfall`. It is 0 as long as the promise holds, and the whole clearance once two agents touch. It has to be 0 in every run, and there may be no contact between two agents either.

The guarantee has to pass both requirements, and each fault has to fail the one on the gap. The command then ends with exit code 1, because the file contains variants that fail.

**The latest answer** (2026-12-23, nine scenes, thirty seeds of a minute). As required. With the guarantee nothing is missing in any of the 270 runs. With either fault, every seed has a scene in which the gap is too small, and in Bottleneck that is so in every run. Contacts alone would hardly have shown it: forgetting the most important limit caused one in all its runs together. Doorway, Crossing and Fleet hardly show the faults at all.

These figures are from before Swarm joined the check, with the start that gives its agents room. The full version is started by hand. CTest runs a small one of about two seconds, `kinetra_bench_guarantee_mutation:demo`, with two seeds of Bottleneck.

## Tuning

**The question.** An agent looks a certain time ahead, keeps a certain distance and reacts at a certain speed. Could other numbers give fewer collisions?

**How.** The computer searches. [`kinetra_bench tune`](Tools-bench#tuning) tries values, looks at the results, and tries again in the direction that seemed better.

```sh
./build-release/kinetra_bench tune labs/demo/experiments/tuning/motion.json --output /tmp/demo-tuning
./build-release/kinetra_bench run labs/demo/experiments/motion-tuning.json --output /tmp/demo-tuned
```

It searches the four values that reciprocal avoidance uses, for as few contacts as possible in the *worst* seed. A good average with one disaster in it does not win. Two things may not happen meanwhile: agents through each other, or more than 1 % fewer trips.

Whoever practises on certain exercises gets good at those exercises. So the search uses seeds 1 to 30, and the second command judges the outcome on seeds 101 to 130, which it has never seen. Terrain does not take part in the search, because its contacts are with falling shapes, and these values have no influence on those.

**The latest answer** (2026-12-05). On the new seeds there are 58.6 % fewer contacts, and as many trips as before: +0.8 % [−0.1, +1.6]. Circle and Fleet do lose some.

| Value | Today | Found |
| --- | --- | --- |
| `responseTime`: how quickly an agent changes speed | 0.25 s | 0.696 s |
| `horizon`: how far ahead it looks | 1.5 s | 0.517 s |
| `clearance`: how much room it keeps | 0.05 units | 0.194 units |
| `passingBias`: how strongly it prefers one side | 0.05 | 0.059 |

So it is better to react calmly, look less far ahead and keep more distance. The values found are not Demo's default yet. Changing the default changes every recorded run, and that is done once, together with the other improvements that are waiting. Until then they are the variant `tuned` in `motion-tuning.json`.
