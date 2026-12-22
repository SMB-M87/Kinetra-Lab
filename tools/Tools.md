# The tools around the labs

Around the labs stands a set of tools of our own: to compare two versions fairly, to film them, to publish them, and to catch mistakes before they are merged. This page lists them by the question they answer. Scripts that Lab shares with the engine are on [Kinetra's tools page](https://github.com/SMB-M87/Kinetra/wiki/Tools).

## Table of contents

- [Is it better, or only different?](#experiments)
- [What does it look like?](#media-and-videos)
- [How do people get it?](#release-and-web-page)
- [Is my change right?](#checks)

[Documentation index](Home) · [Agent guide](Work-agent-guide)

## Experiments

One run proves little, because another random start may turn the answer around. These tools play the same thing many times.

- [Experiment harness](Tools-bench): plays two variants on the same random starts, says which is better and how sure that is, and can search for good settings. For i4sim, Dotio and Demo.
- [Experiment history](Tools-bench-history): the same experiments after every merge, as lines over time. Did a lab slowly get worse?
- [Observing Evo on many seeds](Tools-evo_observe): how do Evo's tribes fare, and does a setting make a difference?

## Media and videos

Pictures and films are made by scripts, so that they can be made again when the program changes.

- [Media capture](Tools-capture): the screenshots and clips in the documentation.
- [A version's video](Tools-capture-video): a film about what is new. There is one of [v0.2.0](Tools-capture-releases-v0_2_0), and one of [v0.3.0](Tools-capture-releases-v0_3_0) in the making.
- [Shorts](Tools-capture-shorts): upright films of one idea each, such as [those of v0.2.0](Tools-capture-shorts-v0_2_0).

## Release and web page

- [Windows release and web page](Tools-release): download the labs, or play them in a browser, and how both are made.
- [Web page tests](Tools-web): does the page work in a real browser, by touch and without a network?
- [Progress page](Tools-progress): how far is the next version, and what was merged since the last one?

## Checks

Most of these run by themselves on every pull request ([continuous integration](Work-ci)), and you can run them on your own machine too.

- [Verification by impact](Tools-verify): I changed these files; what do I have to test? It looks that up in [one table](Tools-verify-impact).
- [clang-tidy on changed files](Tools-tidy): are there likely mistakes in the C++ I changed?
- [Mathematics check](Tools-math_check): did a lab write its own mathematics instead of using Kinetra's?
- [Logic file access check](Tools-logic_io): did the rules of a lab start to read or write files?
- [Coverage report](Tools-coverage): which lines does no test run?
- [CI tools](Tools-ci): who notices when `main` breaks?
