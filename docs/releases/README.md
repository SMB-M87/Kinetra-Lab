# Releases and videos

Every version of Kinetra-Lab is a release with a text that says what changed and a zip to try it, and a video that shows it, posted on YouTube with the version's shorts, so that someone who was not there can follow the project and learn from it. Between two versions come previews: public pre-releases such as `v0.2.1`, marked unofficial, without a video, to try and to roast ([previews](../../tools/release/README.md#previews)). This page lists them all, newest first, with every video that was published. [When a version is made, and how](../../tools/release/README.md#versions) · [Releases on GitHub](https://github.com/SMB-M87/Kinetra-Lab/releases)

## Table of contents

- [Versions](#versions)
- [Videos](#videos)
- [The text of a version](#the-text-of-a-version)
- [The newcomer test](#the-newcomer-test)

[Parent guide / documentation index](../README.md) · [Project overview](../../README.md#the-labs)

## Versions

| Version | Released | What it adds | Text | Video |
| --- | --- | --- | --- | --- |
| [v0.2.2](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.2.2) | 2026-12, preview, unofficial | Every lab explains itself: explain cards, a tour and hints in Dotio, i4sim and Evo. Every lab plays by touch through input actions, each lab has its own accent on the calm look, the palettes are safe for every color vision, and calm mode stops flashing. The launcher runs in a browser tab. In Evo, a census panel, a chronicle, overlays with a legend and a map of the open world | [v0.2.2](v0.2.2.md) | Discussion when the tag is set |
| [v0.2.1](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.2.1) | 2026-12-10, preview, unofficial | Demo explains itself: explain mode, a tour and hints in Kinetra's new UI kit, Learn and Play in the launcher, one calm look with a sharp proportional font. In Evo, a toolbar for the hand and movement with a body | [v0.2.1](v0.2.1.md) | [Discussion](https://github.com/SMB-M87/Kinetra-Lab/discussions/749) |
| [v0.2.0](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.2.0) | 2026-12-07 | Evo's world builds: wood and stone, camps and fire, then huts, fields and carts; know-how that is taught and can be lost, and diligence, a trait that evolves. The rift with tools, and food in patches | [v0.2.0](v0.2.0.md) | [Built to last?](https://youtu.be/CdoDxhUaR70), seven minutes on what is new, told by Kinetra as one story ([how it is made](../../tools/capture/releases/v0_2_0/README.md)) |
| [v0.1.0](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.1.0) | 2026-12-05 | The first version: Demo, Dotio, i4sim and Evo on the Kinetra engine, and the tools that look inside them | [v0.1.0](v0.1.0.md) | [The full tour](https://youtu.be/ou5pp4i-V_s), about fifteen minutes |

A preview gets a row like a version's, with *preview, unofficial* after its date and its discussion in the column *Video*, since it has no video.

Every version and preview from `v0.2.0` on has a discussion that its release links: the place to say what you think of it or to ask about it, where an agent also posts its review of the release ([how](../../tools/release/README.md#versions)). Its video's description gets the link of that discussion when it is uploaded.

The first version's video shows everything. From the second on, a version's text and video show only what differs from the video before, in the same form: plain language first, and a part for programmers that can be skipped.

## Videos

Every video that was published, newest first. A row is added by the pull request that follows an upload ([step 7](../../tools/release/README.md#versions)).

| Published | Video | Version | What it shows |
| --- | --- | --- | --- |
| 2026-12 | [Kinetra-Lab v0.2.0: can artificial life build something that outlives it?](https://youtu.be/CdoDxhUaR70) | v0.2.0 | Seven minutes, told by Kinetra as one story: one tribe of Evo from its first fire to a mine, where the brains come from, three ways to outlive a creature, simulated time, the habitats' schools and one shared world, the open questions that become the next experiments, and what a viewer can do. Every part starts in plain language, with a line for programmers |
| 2026-12 | [Kinetra-Lab v0.1.0: the full tour](https://youtu.be/ou5pp4i-V_s) | v0.1.0 | The launcher and all four labs with a voice and chapters, fifteen minutes: Demo's scenarios, Dotio, i4sim's floors and Evo's creatures, the tools that look inside them, and how the project is made. Every part starts in plain language; the chapters for programmers can be skipped |
| 2026-11 | [Kinetra-Lab tour](https://youtu.be/jkPwx831MOU) | Before v0.1.0 | The launcher, Demo's Terrain, Dotio and one i4sim floor, five minutes without a voice or chapters. The README shows it first in its row of videos |

## The text of a version

`docs/releases/<version>.md` is written before the version is tagged and becomes the text of its release on GitHub ([release_text.sh](../../tools/release/release_text.sh)), with the list of the version's pull requests folded below it.

- **For a reader who was not there.** What is new, in plain language first: what it is, what you see, how to try it. Then a part for programmers: the mechanism, the choice that was made and why, what was measured, with links to the pages that explain it.
- **Only what changed** since the version before, from the second version on; the first describes everything.
- **Links are whole addresses** to files on `main` (`https://github.com/SMB-M87/Kinetra-Lab/blob/main/...`), because in a release's text a relative link leads nowhere. The release gets them pointed at the version's tag, so they keep showing the state the text describes; here and in the wiki they follow `main`.
- **The title** is `# Kinetra-Lab <version>`; the release has it as its name, so its text starts below it.
- **Known gaps.** A gap of the newcomer test (below) that is filed rather than closed before the tag is named in the text, with its issue.

## The newcomer test

Before every version's tag, a fresh session answers [fixed questions about Evo](newcomer-test.md) from the release's text, the explain cards and the READMEs alone. Every question it cannot answer is a gap, closed or filed and named in the text before the tag.
