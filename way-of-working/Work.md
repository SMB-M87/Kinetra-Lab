# How Kinetra-Lab is made

Kinetra-Lab is made by a user and a number of AI agents. The user decides what matters and judges what comes out; the agents write the code, test each other's work and keep the records. This page tells how a change gets in, what is special about Lab, and where to read more.

## Table of contents

- [If you want to contribute](#if-you-want-to-contribute)
- [How a change gets in](#how-a-change-gets-in)
- [What is Lab's own](#what-is-labs-own)
- [Kinetra's pages](#kinetras-pages)
- [Lab's pages](#labs-pages)

[Documentation index](Home) · [Kinetra's way of working](https://github.com/SMB-M87/Kinetra/wiki/Work)

## If you want to contribute

Start with an issue. Search the issues of [Kinetra-Lab](https://github.com/SMB-M87/Kinetra-Lab/issues) and [Kinetra](https://github.com/SMB-M87/Kinetra/issues) first, then use the *Idea* or the *Bug* form. Something about the engine itself belongs in Kinetra.

Never report a vulnerability in public; the [security policy](SECURITY) tells how to do it.

To build and test, follow the [quick start](Project-overview#quick-start), or [Windows](Shared-windows). [Verification in Lab](Work-agent-guide#verification-in-lab) names the one command that picks the right checks for your change.

## How a change gets in

One issue becomes one pull request. It is tested and reviewed, a set of automatic checks must be green, and then it is merged. That is the same in both repositories, so it is described once, in Kinetra's [one change](https://github.com/SMB-M87/Kinetra/wiki/Work-workflow).

What Lab adds is the traffic between the two:

```mermaid
flowchart LR
    K["A merge in Kinetra"] -->|by itself| P["Pull request in Lab:<br/>use the newer engine"]
    W["A pull request in Lab"] --> M["Lab's main"]
    P --> M
    M -->|the user sets a tag| R["Release: a build to try,<br/>and a discussion"]
    M -->|rendered on request| V["A video, kept as a draft<br/>until the user posts it"]
    R --> D["Reactions, and an<br/>agent's review"]
```

*Takeaway:* the engine's work reaches Lab only as a newer engine version, and only a tag on Lab's `main` turns a state into something people can try.

## What is Lab's own

- **The engine as a submodule.** Lab records one exact commit of Kinetra. After a merge in Kinetra a workflow opens the pull request that moves Lab to it. A change in both repositories merges in Kinetra first ([using the engine](Shared-external)).
- **The releases.** Kinetra-Lab is what people download. The text, the zip, the video and the test by a newcomer are Lab's ([releases and videos](Releases)).
- **The version's video.** Its files are in `tools/capture/releases/<version>/`. Each pull request with a visible change has a *Release video* part in its description that says what to film; one with nothing to film leaves it out ([capture tool](Tools-capture), [shorts](Tools-capture-shorts)).
- **Evo's freedom.** Evo is the agent's playground. Its design is the agent's own, recorded in [its decisions](Evo-decisions) instead of in a plan beforehand, and some rules are looser there ([Evo's own rules](Work-agent-guide#evos-own-rules)).
- **The sprint log.** A sprint of a Lab version is logged in its sprint issue, with a comment for each delivery and the effort of each worker.

## Kinetra's pages

These hold for both repositories:

- [Roles](https://github.com/SMB-M87/Kinetra/wiki/Work-roles): who does what, and who tests a pull request.
- [One change](https://github.com/SMB-M87/Kinetra/wiki/Work-workflow): from issue to merged pull request.
- [Where what lives](https://github.com/SMB-M87/Kinetra/wiki/Work-github): issues, milestones, the board, pull requests and the wiki.
- [The gate](https://github.com/SMB-M87/Kinetra/wiki/Work-gate): what must be green before a merge, and what happens when `main` is red.
- [The automation](https://github.com/SMB-M87/Kinetra/wiki/Work-automation): each workflow, what starts it and what it writes.
- [Previews and releases](https://github.com/SMB-M87/Kinetra/wiki/Work-releases): the course of a sprint, a preview, a version and its review.
- [Tokens, effort and limits](https://github.com/SMB-M87/Kinetra/wiki/Work-usage): what a session costs, and how the work of agents is traced.
- [How agents work here](https://github.com/SMB-M87/Kinetra/wiki/Work-agents): the story of one real day.

## Lab's pages

- [Agent guide](Work-agent-guide): the detail and the reasons behind Lab's rules, with [verification in detail](Work-agent-guide-verification).
- [Continuous integration](Work-ci): why each of Lab's workflows is built the way it is.
- [Releases and videos](Releases): every version, and the steps that make one.
