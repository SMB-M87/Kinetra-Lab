# How agents work in Lab

What is Lab's own in how agents and the user work: the release of a version, the captures for its videos, Evo's decisions, the pointer to Kinetra and the sprint log. Everything else, the roles, one change, a sprint and its limits, is in Kinetra's guide [How agents work here](https://github.com/SMB-M87/Kinetra/blob/main/docs/agents.md) (in Kinetra's wiki: [Agents](https://github.com/SMB-M87/Kinetra/wiki/Agents)), which this page only adds to.

## Table of contents

- [Where Lab fits in](#where-lab-fits-in)
- [What is Lab's](#what-is-labs)
- [Open points](#open-points)

[Documentation index](README.md) · [Agent rules](../.agents/README.md)

## Where Lab fits in

```mermaid
flowchart LR
    K["Kinetra: a merge on main"] -->|"lab-pointer workflow"| P["Lab pull request:<br/>the submodule pointer, auto-merge"]
    W["Lab: a worker's pull request"] --> M[Lab main]
    P --> M
    M -->|"user's yes: tag v*"| R["release.yml: the release,<br/>Windows zip, discussion"]
    M -->|"tour.yml, shorts.yml"| V["Draft release Video vX.Y.Z:<br/>tour and shorts"]
    R --> D["Discussion: release-review<br/>and the user's roast"]
```

*Takeaway:* Kinetra's work reaches Lab only through the pointer, and only a tag on Lab's `main` turns a state into a version people can try.

## What is Lab's

- **The release.** A `v*` tag, set by the user, makes `release.yml` publish the release with its text and the Windows zip, and open the version's discussion, where `release-review` and the user's roast meet; before a version's tag, `release-review draft` runs the [newcomer test](releases/newcomer-test.md) ([versions](../tools/release/README.md#versions), [making a version](../tools/release/README.md#making-a-version)). Previews are tags on the previous version's number, by the orchestrator's [release model](../external/Kinetra/.agents/skills/orchestrate/SKILL.md#8-previews-and-the-release).
- **The videos.** `kinetra_capture` renders the tour and the shorts from real sessions with a fixed seed; `tour.yml` and `shorts.yml` put them in the draft *Video vX.Y.Z* ([capture tool](../tools/capture/README.md), [the tour video](../tools/capture/README.md#the-tour-video), [shorts](../tools/capture/shorts/README.md)). Each pull request with a visible change feeds its *Release video* into the shot list they are made from; one with nothing to film leaves the section out.
- **Evo's decisions.** Evo is the agent's playground: its design choices go into [decisions.md](../labs/evo/decisions.md) and the pull request, not into a plan first, and some rules are relaxed there ([Evo's own rules](../.agents/README.md#evos-own-rules)).
- **The pointer.** Lab tracks Kinetra as the submodule `external/Kinetra`. After a Kinetra merge, Kinetra's `lab-pointer` workflow opens the pointer-only pull request here; a change in both repositories merges Kinetra first ([Git with the engine submodule](../.agents/README.md#git-with-the-engine-submodule), [external dependencies](../external/README.md)).
- **The sprint log.** A sprint of a Lab version keeps its log in its sprint issue, with a comment per delivery and the effort of each worker ([orchestrate](../external/Kinetra/.agents/skills/orchestrate/SKILL.md#7-track-the-course)).
- **Verification.** Lab picks its checks with `tools/verify/verify_impact.py` ([verification in Lab](../.agents/README.md#verification-in-lab)).

## Open points

- The guide is linked by its GitHub address until the submodule pointer reaches the Kinetra commit that adds it; then the link can become relative.
