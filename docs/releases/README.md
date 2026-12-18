# Releases and videos

Every version of Kinetra-Lab is a release: a text on what changed, a zip to try it, and a video on YouTube that shows it, so that someone who was not there can follow the project. Between two versions come [previews](#previews): public pre-releases such as `v0.2.1`, marked unofficial and without a video. This page lists every version and video, newest first, and is the home of [the version process](#the-version-process). [Releases on GitHub](https://github.com/SMB-M87/Kinetra-Lab/releases)

## Table of contents

- [Versions](#versions)
- [Videos](#videos)
- [The version process](#the-version-process)
  - [When a version is made](#when-a-version-is-made)
  - [Previews](#previews)
  - [Making a version](#making-a-version)
- [The text of a version](#the-text-of-a-version)
- [The newcomer test](#the-newcomer-test)

[Parent guide / documentation index](../README.md) · [Project overview](../../README.md#the-labs)

## Versions

| Version | Released | What it adds | Text | Video |
| --- | --- | --- | --- | --- |
| [v0.2.3](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.2.3) | 2026-12, preview, unofficial | The same in every lab: pause, one tick and slow motion with the same keys, and sound behind one switch. Dotio's map of where you have been; Evo's hand gets STONE, DROUGHT and HUNTERS. Settings that survive a restart in a data folder, and a Demo scene or a Dotio difficulty as a file to change and play without a build | [v0.2.3](v0.2.3.md), [test script](v0.2.3-test-script.md) | Discussion when the tag is set |
| [v0.2.2](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.2.2) | 2026-12, preview, unofficial | Every lab explains itself: explain cards, a tour and hints in Dotio, i4sim and Evo. Every lab plays by touch through input actions, each lab has its own accent on the calm look, the palettes are safe for every color vision, and calm mode stops flashing. The launcher runs in a browser tab. In Evo, a census panel, a chronicle, overlays with a legend and a map of the open world | [v0.2.2](v0.2.2.md) | Discussion when the tag is set |
| [v0.2.1](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.2.1) | 2026-12-10, preview, unofficial | Demo explains itself: explain mode, a tour and hints in Kinetra's new UI kit, Learn and Play in the launcher, one calm look with a sharp proportional font. In Evo, a toolbar for the hand and movement with a body | [v0.2.1](v0.2.1.md) | [Discussion](https://github.com/SMB-M87/Kinetra-Lab/discussions/749) |
| [v0.2.0](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.2.0) | 2026-12-07 | Evo's world builds: wood and stone, camps and fire, then huts, fields and carts; know-how that is taught and can be lost, and diligence, a trait that evolves. The rift with tools, and food in patches | [v0.2.0](v0.2.0.md) | [Built to last?](https://youtu.be/CdoDxhUaR70), seven minutes on what is new, told by Kinetra as one story ([how it is made](../../tools/capture/releases/v0_2_0/README.md)) |
| [v0.1.0](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.1.0) | 2026-12-05 | The first version: Demo, Dotio, i4sim and Evo on the Kinetra engine, and the tools that look inside them | [v0.1.0](v0.1.0.md) | [The full tour](https://youtu.be/ou5pp4i-V_s), about fifteen minutes |

A preview gets a row like a version's, with *preview, unofficial* after its date and its discussion in the column *Video*, since it has no video.

Every version and preview from `v0.2.0` on has a discussion that its release links: the place to say what you think of it or to ask about it, where an agent also posts its review of the release ([how](#making-a-version)). Its video's description gets the link of that discussion when it is uploaded.

The first version's video shows everything. From the second on, a version's text and video show only what differs from the video before, in the same form: plain language first, and a part for programmers that can be skipped.

## Videos

Every video that was published, newest first. A row is added by the pull request that follows an upload ([step 7](#making-a-version)).

| Published | Video | Version | What it shows |
| --- | --- | --- | --- |
| 2026-12 | [Kinetra-Lab v0.2.0: can artificial life build something that outlives it?](https://youtu.be/CdoDxhUaR70) | v0.2.0 | Seven minutes, told by Kinetra as one story: one tribe of Evo from its first fire to a mine, where the brains come from, three ways to outlive a creature, simulated time, the habitats' schools and one shared world, the open questions that become the next experiments, and what a viewer can do. Every part starts in plain language, with a line for programmers |
| 2026-12 | [Kinetra-Lab v0.1.0: the full tour](https://youtu.be/ou5pp4i-V_s) | v0.1.0 | The launcher and all four labs with a voice and chapters, fifteen minutes: Demo's scenarios, Dotio, i4sim's floors and Evo's creatures, the tools that look inside them, and how the project is made. Every part starts in plain language; the chapters for programmers can be skipped |
| 2026-11 | [Kinetra-Lab tour](https://youtu.be/jkPwx831MOU) | Before v0.1.0 | The launcher, Demo's Terrain, Dotio and one i4sim floor, five minutes without a voice or chapters. The README shows it first in its row of videos |

## The version process

A version is a tag `v<major>.<minor>.<patch>` on a commit of `main`, such as `v0.1.0`. It exists so that someone who was not there can see what changed and learn from it: its [release](https://github.com/SMB-M87/Kinetra-Lab/releases) holds a text that explains that state and a build to try. Its videos, a tour and the version's shorts, wait in a draft release *Video vX.Y.Z* until the user posts them on YouTube and X at their own pace (the user's decision of 2026-12-08). Which script and workflow publishes each part: [the release tool](../../tools/release/README.md#versions).

### When a version is made

Not every merge is a release.

| What happens | How often | What it gives |
| --- | --- | --- |
| A merge to `main` | Every time | Nothing on the releases page. The zip is built as a check when the merge can change it, and stays an artifact of that run |
| A version | When its milestone is finished: `main` holds something new to see or to use since the version before. About a week apart, and at most once a day | A numbered release with its text and its zip, the draft *Video vX.Y.Z* with its tour and its shorts, and a README that shows that state. A version is always all of them: no zip without a video, and no video without a zip |

- **Something new to see or to use**: a lab, a scenario or a behavior, a visible change in an application, or a new way to look inside one. Documentation, tests, tools and a restructuring make no version on their own; they ride along with the next one.
- **About a week is the aim, not a rule.** A version goes out when what its milestone holds is finished, on whatever day that is, and may take two weeks. The aim exists so that the work gets a review from the user and from other users, in the version's discussion ([issue 573](https://github.com/SMB-M87/Kinetra-Lab/issues/573)).
- **At most one a day.** What a day merged goes into one version, so a text and a video have something to explain.
- **Two milestones at most**, without a date: the version in the making (the sprint) and the one after it, such as `v0.3.0`, with the same name in Lab and in Kinetra for Kinetra's part. A description names the version's sentence, its tracks and, for the version in the making, the order. Everything further ahead is backlog without a milestone, and a closed milestone is a released version; the [Kinetra roadmap](https://github.com/users/SMB-M87/projects/8) board shows the sprint, the backlog and the release log ([planning by version](https://github.com/SMB-M87/Kinetra/wiki/Work-github#planning-by-version)).
- **The user decides** that a state becomes a version, and approves its videos and its text before the tag. An agent proposes a version when the rule above is met and prepares it by the steps below. It never tags on its own ([Git rules](https://github.com/SMB-M87/Kinetra/wiki/Work-agent-guide#git)): the user sets the tag, or tells an agent to in so many words after watching the draft's tour.
- **Numbering** (the user's scheme of 2026-12-09). A sprint's [previews](#previews) count up from `.1`, one each time the user publishes one, and the sprint ends in the next `.0`; after `vX.Y.0` the next sprint's first preview is `vX.Y.1`. There is no separate repair release: a fix to `vX.Y.0` ships in that first preview. After `v0.9.x` comes `v1.0.0`; there is no `v0.10.0`. Every tag is new, never a moved one.

  ```text
  v0.2.0 → v0.2.1 → v0.2.2 → … → v0.2.7 → v0.3.0 → v0.3.1 → … → v0.9.x → v1.0.0
  official  previews of the v0.3.0 sprint   official  previews …        official
  ```
- **The first version**, `v0.1.0`, describes and shows everything: its video is the full tour. From the second on, text and video show only what differs from the video before, so that someone who watched that one can follow each change without seeing the rest again. How such a video is made from the scenes of the changes is designed in [issue 487](https://github.com/SMB-M87/Kinetra-Lab/issues/487) and not built: the *Tour* workflow renders the full tour.

### Previews

Between two versions come public **previews**: `v0.2.1`, `v0.2.2`, … on the way to `v0.3.0`, each the newest state as a whole, not a patch on the one before (the user's decision of 2026-12-09, [#699](https://github.com/SMB-M87/Kinetra-Lab/issues/699)). Only `vX.Y.0` is official. A preview exists to be tried and roasted before the version's tour is made, so the course can change while it is still cheap.

- **The user decides when** a preview is published for review (set by the user on 2026-12-16, [#932](https://github.com/SMB-M87/Kinetra-Lab/issues/932); the orchestrator's side is [SMB-M87/Kinetra#395](https://github.com/SMB-M87/Kinetra/issues/395)). An orchestrator may propose one at any time and tags only after the user's go on that proposal. A finished milestone publishes nothing by itself, and the sprint does not wait for the user's review of a preview.

```mermaid
flowchart LR
    M["an orchestrator proposes a preview, at any time"] --> Yes{"the user's go, each time"}
    Yes --> Tag["tag v0.2.x"] --> Pre["release.yml: a pre-release, with zip, text and discussion"]
    Pre --> Review["/release-review and the user's roast, in its discussion"]
    Review --> Next["issues, while the sprint goes on"]
```

- **The tag** needs the user's yes each time, since a tag is public and cannot be taken back. Before the user sets it, the tagged commit holds `docs/releases/<tag>.md`: a clear title and what changed since the previous version, the release's text (the user's decision of 2026-12-11, [#772](https://github.com/SMB-M87/Kinetra-Lab/issues/772)). The [overview](#versions) gets its row, marked unofficial.
- **No videos.** A preview has no tour or shorts; the version's tour shows everything since the version before ([how the workflows skip a preview](../../tools/release/README.md#previews)).
- **Its discussion** is where its review and the user's roast go; the board's *Release log* lists what each preview delivered ([the board](https://github.com/SMB-M87/Kinetra/wiki/Work-github#the-board)).

### Making a version

```mermaid
flowchart LR
    Text["Text in docs/releases, shorts in tools/capture/shorts, README clips refreshed"] --> Run["Run the Tour and Shorts workflows on main, with the version"]
    Run --> Preview["draft Video vX.Y.Z: tour, shorts, their texts"]
    Preview --> Watch{"the user watches and reads"}
    Watch -->|"a fault"| Fix["pull request, then run again"] --> Run
    Watch -->|"approved"| Newcomer["newcomer test: release-review draft answers the fixed questions"]
    Newcomer -->|"a gap"| Gap["closed by a pull request, or filed and named in the text"] --> Run
    Newcomer -->|"no open gap"| Tag["tag on the preview's commit"]
    Tag --> Zip["release.yml: the Windows zip"]
    Tag --> Video["tour.yml and shorts.yml: the approved tour, the shorts of the tag"]
    Zip --> Release["release v*, with the text"]
    Video --> Preview
    Preview --> Upload["post on YouTube and X, at the user's pace"] --> Link["README and overview link the video"]
    Release --> Discussion["its discussion: reactions and an agent's review"]
    Link --> Close["the version's issue and milestone close, the next version is the sprint"]
    Discussion --> Close
```

*Takeaway:* nothing is tagged before the user has watched the video and read the text of exactly that commit, and before every gap of the newcomer test is closed or named in the text, and the version's draft keeps that video, not a new render. The public release holds no video.

The last issue of a version's milestone is the version's own issue, with these steps as its checklist ([#578](https://github.com/SMB-M87/Kinetra-Lab/issues/578) is the first). Its turn comes when every other issue of the milestone is closed.

1. **Text and shorts.** Write [`docs/releases/<version>.md`](#the-text-of-a-version) and add the version's row to the overview, in a pull request. The same pull request writes the version's [shorts](../../tools/capture/shorts/README.md#change-it) in `tools/capture/shorts/<v0_3_0>/`: ten or more, one idea each, about what the version shows; fewer when it has less to show, and the hand-over says so. The *Release video* blocks of the version's pull requests with a visible change (the others leave the section out; [template](https://github.com/SMB-M87/Kinetra/wiki/Work-workflow#the-pull-request-description)) give its parts: a title card and a plain and a programmer's line per visible change.
2. **Clips.** Refresh the README's screenshots and clips that the changes since the version before made stale, by the [media guide's table](../media/README.md#which-captures-a-change-makes-stale), look at each and commit them, so the README shows the state the version describes.
3. **Preview.** Run the *Tour* and the *Shorts* workflows on `main` (*Actions*, *Run workflow*, in the GitHub app too) and give them the version. After some forty minutes the draft *Video vX.Y.Z* on the [releases page](https://github.com/SMB-M87/Kinetra-Lab/releases), seen only by people with push access, holds the tour and the shorts; its text names the commit each was rendered from, the title and the description to copy, the version's text, and the posting schedule of the shorts.
4. **Approve.** The user watches the videos and reads the text. A fault becomes a pull request, and the workflow runs again on the new `main`.
   - **The newcomer test.** A fresh session runs `/release-review draft`, which answers the [fixed questions about Evo](newcomer-test.md) from the version's text, the explain cards and the READMEs alone. Every gap it names is closed by a pull request, or filed as an issue and named in the version's text, before the tag ([issue 790](https://github.com/SMB-M87/Kinetra-Lab/issues/790)).
5. **Tag.** The tag goes on the preview's commit: `git tag v0.1.0 <commit>` and `git push origin v0.1.0`, or on GitHub *Releases*, *Draft a new release*, with the new tag and that commit as its target. `release.yml` publishes the release with the zip and the text and gives it its discussion in *Announcements*, so the release's page links the place to react. `tour.yml` keeps the draft's tour when it was rendered from the tagged commit, and renders the tagged commit into the draft otherwise, which takes as long again; `shorts.yml` renders the version's shorts of the tagged commit into the draft. A release made on GitHub's page gets its text and title from the workflow as well, so its description can stay empty there.
6. **Upload.** The tour goes to YouTube with the title and the description from the draft, and the shorts to YouTube and X by the draft's posting schedule, and the description's last line links the release's discussion, the place to react. The user does that by hand, from the download, on a phone too; an upload by the workflow is designed in [issue 487](https://github.com/SMB-M87/Kinetra-Lab/issues/487) and not built.
7. **Link.** A pull request appends the new video to the [README's row of videos](../../README.md#the-labs), oldest first, as a thumbnail `docs/media/kinetra-lab-<version>-thumbnail.png` linked to `https://youtu.be/<id>` with a one-line caption (a tour's comes from `tour_thumbnail.sh`, a version video's from its own pipeline), lists the file in the [media guide](../media/README.md#files), and gives the [overview](#videos) the video's row.
8. **Review.** The user asks a new session for `/release-review <version>`: an agent that did not build the version tries the release as a newcomer would, files its bugs as issues and posts its review in the release's discussion ([skill](https://github.com/SMB-M87/Kinetra/blob/main/.agents/skills/release-review/README.md), [issue 594](https://github.com/SMB-M87/Kinetra-Lab/issues/594)). `/release-review draft` does the same for the draft's tour before the tag, in the chat, with the newcomer test (step 4). The next version is shaped with the review and the reactions under it.
9. **Close.** Once the steps above are done, the user's YouTube edits included, the version's issue closes, and its milestone in both repositories. The next version is then the sprint by itself; an agent opens the milestone after it and proposes from the backlog what it would hold (`roadmap` skill). Closing earlier, with the link's pull request, left #578 open on steps that came after it.

The scripts and workflows of each step, and how to repair a release afterwards: [the release tool](../../tools/release/README.md#making-a-version).

## The text of a version

`docs/releases/<version>.md` is written before the version is tagged and becomes the text of its release on GitHub ([release_text.sh](../../tools/release/release_text.sh)), with the list of the version's pull requests folded below it, grouped by label ([release notes](../../tools/release/README.md#release-notes)).

- **For a reader who was not there.** What is new, in plain language first: what it is, what you see, how to try it. Then a part for programmers: the mechanism, the choice that was made and why, what was measured, with links to the pages that explain it.
- **Only what changed** since the version before, from the second version on; the first describes everything.
- **Links are whole addresses** to files on `main` (`https://github.com/SMB-M87/Kinetra-Lab/blob/main/...`), because in a release's text a relative link leads nowhere. The release gets them pointed at the version's tag, so they keep showing the state the text describes; here and in the wiki they follow `main`.
- **The title** is `# Kinetra-Lab <version>`; the release has it as its name, so its text starts below it.
- **Known gaps.** A gap of the newcomer test (below) that is filed rather than closed before the tag is named in the text, with its issue.

## The newcomer test

Before every version's tag, a fresh session answers [fixed questions about Evo](newcomer-test.md) from the release's text, the explain cards and the READMEs alone. Every question it cannot answer is a gap, closed or filed and named in the text before the tag.
