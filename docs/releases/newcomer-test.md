# The newcomer test

Fixed questions about Evo that a fresh session, without any context, answers before every version's tag, from the game and the documentation alone: the release's text, the explain cards, the READMEs reached from the [project overview](../../README.md) and the pages beside them in `labs/<lab>/docs/`, such as the cards pages (`labs/<lab>/docs/cards.md`). A question without an answer there, or with an answer the game contradicts, is a gap; every gap is closed, or filed and named in the version's text, before the tag ([issue 790](https://github.com/SMB-M87/Kinetra-Lab/issues/790)).

## Table of contents

- [How the test runs](#how-the-test-runs)
- [For a viewer](#for-a-viewer)
- [For a developer](#for-a-developer)
- [Changing the questions](#changing-the-questions)

[Parent guide](README.md) · [Documentation index](../README.md) · [Evo](../../labs/evo/README.md)

## How the test runs

The `release-review` skill runs it, in its review of the draft before the tag and of every version ([the newcomer test](https://github.com/SMB-M87/Kinetra/blob/main/.agents/skills/release-review/SKILL.md#the-newcomer-test), linked by its GitHub address until the submodule pointer reaches it). It answers each question in a line or two, with the place where the answer stood, and names each gap as **G1**, **G2** and on under *Newcomer test* in its review. The orchestrator's release step holds the tag until every gap is closed, or filed and named in the version's text ([orchestrate, step 8](../../external/Kinetra/.agents/skills/orchestrate/SKILL.md#8-previews-and-the-release)).

The questions are the same for every version, so a gap shows however much else changed. They ask what Evo is, not what one version added.

## For a viewer

What someone sees who starts Evo from the launcher.

1. **What is Evo**, in two sentences, and how do you start it?
2. **The habitats.** Which worlds can you start, and what does each one test: what is its law?
3. **The creatures.** What is a grazer, what is a hunter, and where do their brains come from?
4. **The camp.** What is a camp, how does one begin, and what does its fire do?
5. **The crafts.** Which crafts are there, in which order, and what does each one make or change?
6. **Know-how.** How does a grazer learn a craft, and how can a tribe lose it?
7. **The brain panel.** What does the panel at the right show when you click a creature: its senses, its hidden units, its outputs?
8. **The hand.** What can you do to the world yourself, and how?
9. **The statistics.** What do the lines of the statistics count, and what do the tribes' colors mean?
10. **Explain mode.** How do you find out what anything on the screen is?

## For a developer

What someone needs who wants to change Evo.

11. **Where a rule lives.** In which file and function is what a creature senses, when a camp makes a craft, and which world the launcher started?
12. **A new habitat.** What does it take to add a habitat with a law of its own, and which tests fail until it is complete?
13. **A new craft.** What does it take to add a craft to the ladder?
14. **Determinism.** Does a seed give the same run every time, and what changes a recorded fingerprint?
15. **Measuring.** How do you run Evo without a window across many seeds, and where do the measured findings stand?

## Changing the questions

Add a question when a version brings something a newcomer must understand that no question covers, such as a new kind of world or a new panel; reword one when the game changed what it asks about. Remove a question only when its subject is gone from Evo. Keep each question one line, answerable in a line or two, and about Evo as it is, not about one version.
