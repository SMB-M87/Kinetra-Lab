# Making a version of Kinetra-Lab

A version is the state of Kinetra-Lab at one moment, with a text that explains it, a build to try and a video that shows it. This page holds the steps from an almost finished milestone to a closed one. The most important rule comes first: nothing gets a version number before the user has watched the video and read the text of exactly that state.

## Table of contents

- [Before the tag](#before-the-tag)
- [From the tag on](#from-the-tag-on)
- [The steps](#the-steps)
- [When a step goes wrong](#when-a-step-goes-wrong)

[Releases and videos](Releases) · [Documentation index](Home)

## Before the tag

A *tag* is the mark in Git that turns a commit into a version. Only the user sets one. Until then everything is prepared on `main`, and faults can still be repaired:

```mermaid
flowchart LR
    Text["Text, shorts and<br/>fresh clips on main"] --> Run["Video and Shorts<br/>workflows render"]
    Run --> Draft["Draft release:<br/>video, shorts, texts"]
    Draft --> Watch{"The user watches<br/>and reads"}
    Watch -->|a fault| Fix["A pull request"] --> Run
    Watch -->|approved| Newcomer["Newcomer test"]
    Newcomer -->|a gap| Gap["Closed, or filed and<br/>named in the text"] --> Run
    Newcomer -->|no open gap| Tag["The user's tag"]
```

*Takeaway:* a change after the approval goes around the loop once more, so what is tagged is what was approved.

## From the tag on

```mermaid
flowchart LR
    Tag["The tag"] --> Zip["Release: zip, text,<br/>discussion"]
    Tag --> Video["The draft keeps the<br/>approved video"]
    Video --> Upload["The user posts on<br/>YouTube and X"] --> Link["README and overview<br/>link the video"]
    Zip --> Discussion["Reactions, and an<br/>agent's review"]
    Link --> Close["Issue and milestone close"]
    Discussion --> Close
```

*Takeaway:* the workflows publish the release, the user posts the video. The public release holds no video.

## The steps

The last issue of a version's milestone is the version's own issue, with these steps as its checklist. Its turn comes when every other issue of the milestone is closed.

1. **Text and shorts.** One pull request writes [the text](Releases-rules#the-text-of-a-version) in `docs/releases/<version>.md`, adds the version's row to [the overview](Releases#versions), and writes its [shorts](Tools-capture-shorts) in `tools/capture/shorts/<v0_3_0>/`.
2. **Clips.** Refresh the README's screenshots and clips that became stale since the version before, by the [media guide](Media). Look at each and commit them. The README then shows the state that the version describes.
3. **Render.** Run the *Video* and the *Shorts* workflows on `main` with the version as input (*Actions*, *Run workflow*; the GitHub app can do it too). After some forty minutes there is a draft release *Video vX.Y.Z*, seen only by people with push access.
4. **Approve.** The user watches the videos and reads the text. A fault becomes a pull request, and the workflows run again on the new `main`.
5. **Newcomer test.** A fresh session runs `/release-review draft` and answers the [fixed questions about Evo](Releases-newcomer-test). Every gap it names is closed by a pull request, or filed as an issue and named in the version's text, before the tag.
6. **Tag.** The user tags the commit that was approved: `git tag v0.1.0 <commit>` and `git push origin v0.1.0`. On GitHub it can be done with *Releases*, *Draft a new release*, with the new tag and that commit as its target.
7. **Upload.** The user puts the video on YouTube with the title and description from the draft, and the shorts on YouTube and X by the draft's schedule. The last line of the video's description links the release's discussion. This is done by hand, from the download, also on a phone; an upload by a workflow is designed but not built.
8. **Link.** A pull request adds the video to the [README's row](Project-overview#the-labs), oldest first, lists its thumbnail in the [media guide](Media), and gives [the overview](Releases#videos) its row.
9. **Review.** The user asks a new session for `/release-review <version>`. An agent that did not build the version tries it as a newcomer would, files its bugs as issues and posts its review in the discussion ([skill](https://github.com/SMB-M87/Kinetra/wiki/Skill-release-review)). The next version is shaped with that review and the reactions under it.
10. **Close.** Only when all of this is done, the user's edits on YouTube included, the version's issue closes, and then its milestone in both repositories. The next version is then the sprint by itself. An agent opens the milestone after it and proposes from the backlog what it would hold.

Some more about four of these:

**The shorts** (step 1) are ten or more, one idea each, about what the version shows. Fewer is fine when it has less to show, and then the hand-over says so. The *Release video* parts of the version's pull requests supply the material: for each visible change a title card, a plain line and a programmer's line.

**The draft** (step 3) holds the video, the shorts and a text. That text names the commit each was rendered from, the title and description to copy, the version's text and the schedule for posting. The *Video* workflow needs [the version's own film script](Tools-capture-video#the-film-script-of-a-version) and fails without one. As long as that script delivers loose shots, as for `v0.3.0` now, the draft calls them footage: there is no video to approve yet.

**The tag** (step 6) starts three workflows. `release.yml` publishes the release with the zip and the text, and gives it a discussion in *Announcements*. `video.yml` keeps the draft's video when it was rendered from the tagged commit; otherwise it renders that commit, which takes as long again. `shorts.yml` renders the shorts of the tagged commit into the draft. A release made on GitHub's page gets its title and text from the workflow too, so its description can stay empty.

**The thumbnail** (step 8) is `docs/media/kinetra-lab-<version>-thumbnail.png`, linked to `https://youtu.be/<id>` with one line of caption. It comes out of the version's own folder, `tools/capture/releases/<version>/`.

## When a step goes wrong

The scripts and workflows behind each step, and how to repair a release afterwards, are on the page of [the release tool](Releases#making-a-version).

Do not close the version's issue early, together with the pull request of step 8. The review comes after it and would then have no place to be ticked off. That happened once.
