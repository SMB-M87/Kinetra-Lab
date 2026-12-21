# How agents work in Lab

What only Lab has in how agents and the user work: the pointer to Kinetra, the release mechanics, the version's video, Evo's decisions and the sprint log. The roles are in Kinetra's [Roles](https://github.com/SMB-M87/Kinetra/wiki/Work-roles), one change in [One change](https://github.com/SMB-M87/Kinetra/wiki/Work-workflow), a sprint and its limits in [Tokens, effort and limits](https://github.com/SMB-M87/Kinetra/wiki/Work-usage), and the release process in [Previews and releases](https://github.com/SMB-M87/Kinetra/wiki/Work-releases).

## Table of contents

- [Where Lab fits in](#where-lab-fits-in)
- [What is Lab's](#what-is-labs)

[Documentation index](Home) · [Way of working](Work) · [Agent rules](Work-agent-guide)

## Where Lab fits in

```mermaid
flowchart LR
    K["Kinetra: a merge on main"] -->|"lab-pointer workflow"| P["Lab pull request:<br/>the submodule pointer, auto-merge"]
    W["Lab: a worker's pull request"] --> M[Lab main]
    P --> M
    M -->|"user's yes: tag v*"| R["release.yml: the release,<br/>Windows zip, discussion"]
    M -->|"tour.yml, shorts.yml"| V["Draft release Video vX.Y.Z:<br/>the version's video and shorts"]
    R --> D["Discussion: release-review<br/>and the user's roast"]
```

*Takeaway:* Kinetra's work reaches Lab only through the pointer, and only a tag on Lab's `main` turns a state into a version people can try.

## What is Lab's

- **The pointer.** Lab tracks Kinetra as the submodule `external/Kinetra`. After a Kinetra merge, Kinetra's `lab-pointer` workflow opens the pointer-only pull request here; a change in both repositories merges Kinetra first ([Git with the engine submodule](Work-agent-guide#git-with-the-engine-submodule), [external dependencies](Shared-external)).
- **The release.** Kinetra-Lab is what gets released; the steps, scripts and workflows of a version are in [making a version](Releases#making-a-version), and the [newcomer test](Releases-newcomer-test) holds Lab's fixed questions about Evo.
- **The version's video.** Its files live in `tools/capture/releases/<version>/`; `tour.yml` and `shorts.yml` put the version's video and its shorts in the draft *Video vX.Y.Z* ([tour.yml](Work-ci-release#touryml-the-video), [capture tool](Tools-capture), [shorts](Tools-capture-shorts)). Each pull request with a visible change feeds its *Release video* into the shot list; one with nothing to film leaves the section out.
- **Evo's decisions.** Evo is the agent's playground: its design choices go into [decisions.md](Evo-decisions) and the pull request, not into a plan first, and some rules are relaxed there ([Evo's own rules](Work-agent-guide#evos-own-rules)).
- **The sprint log.** A sprint of a Lab version keeps its log in its sprint issue, with a comment per delivery and the effort of each worker ([orchestrate](https://github.com/SMB-M87/Kinetra/blob/main/.agents/skills/orchestrate/SKILL.md#7-track-the-course)).
- **Verification.** Lab picks its checks with `tools/verify/verify_impact.py` ([verification in Lab](Work-agent-guide#verification-in-lab)).
