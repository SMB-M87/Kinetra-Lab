# Releases and videos of Kinetra-Lab

Every version of Kinetra-Lab comes with a text about what changed, a build to try and a video that shows it, so that someone who was not there can follow the project. In between come previews: the newest state, to try and to criticize while changing course is still cheap. This page lists them all, newest first, and tells in short how one is made.

## Table of contents

- [Versions](#versions)
- [Videos](#videos)
- [The version process](#the-version-process)
- [Making a version](#making-a-version)
- [The newcomer test](#the-newcomer-test)

[Documentation index](Home) · [Way of working](Work) · [Project overview](Project-overview#the-labs) · [Kinetra's previews and releases](https://github.com/SMB-M87/Kinetra/wiki/Work-releases) · [Releases on GitHub](https://github.com/SMB-M87/Kinetra-Lab/releases)

Subpages: [Making a version](Releases-making) · [When and what](Releases-rules) · [The newcomer test](Releases-newcomer-test)

## Versions

| Version | Released | What it adds | Text | Video |
| --- | --- | --- | --- | --- |
| v0.3.0 | Not tagged yet | Evo opens on one creature whose family has to find fire before the night, in one large world with four places to start. Two new labs, Reversi and Skatepark. Gifts, a hunter and replays in Dotio, your own factory in i4sim, and all labs in a browser | [v0.3.0](Releases-v0.3.0) | [Still being made](Tools-capture-releases-v0_3_0) |
| [v0.2.3](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.2.3) | 2026-12, preview, unofficial | Pause, one tick and slow motion with the same keys in every lab, and sound behind one switch. A map in Dotio; STONE, DROUGHT and HUNTERS for Evo's hand. Settings that survive a restart, and scenes as files to change without a build | [v0.2.3](Releases-v0.2.3), [test script](Releases-v0.2.3-test-script) | Discussion when the tag is set |
| [v0.2.2](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.2.2) | 2026-12, preview, unofficial | Every lab explains itself and plays by touch, with colors that are safe for every color vision and a calm mode. The launcher runs in a browser. In Evo a census panel, a chronicle, overlays and a map | [v0.2.2](Releases-v0.2.2) | Discussion when the tag is set |
| [v0.2.1](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.2.1) | 2026-12-10, preview, unofficial | Demo explains itself, in a new calm look with a sharp font. In Evo a toolbar for the hand, and movement with a body | [v0.2.1](Releases-v0.2.1) | [Discussion](https://github.com/SMB-M87/Kinetra-Lab/discussions/749) |
| [v0.2.0](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.2.0) | 2026-12-07 | Evo's world builds: wood and stone, camps and fire, huts, fields and carts. Know-how that is taught and can be lost, and diligence, a trait that evolves. The rift with tools, and food in patches | [v0.2.0](Releases-v0.2.0) | [Built to last?](https://youtu.be/CdoDxhUaR70), seven minutes ([how it is made](Tools-capture-releases-v0_2_0)) |
| [v0.1.0](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.1.0) | 2026-12-05 | The first version: Demo, Dotio, i4sim and Evo, and the tools that look inside them | [v0.1.0](Releases-v0.1.0) | [The full tour](https://youtu.be/ou5pp4i-V_s), about fifteen minutes |

Some things a preview's text announced have changed again since; the pages of the labs tell how it is now.

Every version and preview from `v0.2.0` on has a discussion, which its release links. That is the place to say what you think of it or to ask something. An agent posts its own review there too.

A preview has no video. Its row says *preview, unofficial* and has the discussion in the last column.

## Videos

Every video that was published, newest first. Each part starts in plain language; what is for programmers can be skipped.

**[Kinetra-Lab v0.2.0: can artificial life build something that outlives it?](https://youtu.be/CdoDxhUaR70)** (December 2026, seven minutes). Told as one story: a tribe of Evo from its first fire to a mine, where the brains come from, three ways to outlive a creature, the schools and the shared world, and the open questions that become the next experiments.

**[Kinetra-Lab v0.1.0: the full tour](https://youtu.be/ou5pp4i-V_s)** (December 2026, fifteen minutes, with a voice and chapters). The launcher and all four labs: Demo's scenarios, Dotio, i4sim's floors and Evo's creatures, the tools that look inside them, and how the project is made.

**[Kinetra-Lab tour](https://youtu.be/jkPwx831MOU)** (November 2026, five minutes, without a voice). From before the first version: the launcher, Demo's Terrain, Dotio and one floor of i4sim. The README shows it first in its row of videos.

## The version process

A version is a *tag* on a commit of `main`, such as `v0.3.0`, and only the user sets one. It is made when its milestone is finished and there is something new to see. Numbers ending in `.0` are official; the others are previews. [When and what](Releases-rules) has the exact rules, for the numbering, the previews and the text.

```mermaid
flowchart LR
    Work["The milestone<br/>is finished"] --> Prepare["Text, video, shorts<br/>as a draft"]
    Prepare --> Approve["The user watches<br/>and reads"]
    Approve -->|a fault| Prepare
    Approve --> Tag["The user's tag"]
    Tag --> Public["Release with a build<br/>and a discussion"]
    Public --> Review["Reactions and<br/>a review"]
    Review --> Next["The next version"]
```

*Takeaway:* everything is prepared and approved before the tag, and what people say about a version shapes the next one.

## Making a version

First comes a pull request with the text, then a rendered draft of the video that the user approves, then the test by a newcomer. After the user's tag the workflows publish the release, the user posts the video, and an agent that did not build the version reviews it. [Making a version](Releases-making) holds every step as a checklist. The scripts behind them are the [release tool's](Tools-release).

## The newcomer test

Before the tag of every version, a fresh session answers [fixed questions about Evo](Releases-newcomer-test) from the text, the cards in the game and the documentation alone. What it cannot answer is a gap, which is closed, or filed and named in the text, before the tag.
