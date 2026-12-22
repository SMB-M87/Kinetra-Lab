# Workflows that make a release and its videos

A version starts with a tag, and the tag starts three workflows. One builds the program and publishes the release, one renders the video about it, one renders the short films. This page explains when each runs, why it sometimes does nothing, and how they stay out of each other's way. How to make a version, step by step, is on [the releases page](Releases#making-a-version).

## Table of contents

- [What a tag starts](#what-a-tag-starts)
- [release.yml: the program](#releaseyml-the-program)
- [tour.yml: the video](#touryml-the-video)
- [shorts.yml: the short films](#shortsyml-the-short-films)
- [Who waits for whom](#who-waits-for-whom)
- [Starting one by hand](#starting-one-by-hand)

[Continuous integration](Work-ci) · [Documentation index](Home)

## What a tag starts

```mermaid
flowchart LR
    Tag["a tag, such as v0.3.0"] --> Release["release.yml"]
    Tag --> Tour["tour.yml"]
    Tag --> Shorts["shorts.yml"]
    Release --> Public["the public release:<br/>zip, web page, text, discussion"]
    Release --> Site["the website"]
    Tour --> Draft["a draft only we can see"]
    Shorts --> Draft
    Draft --> User["the user posts the films"]
```

*Takeaway:* the program is published at once. The films wait until a person has watched them.

If the last number of the tag is not 0, it is a *preview*. Then GitHub marks the release as a pre-release, and the two video workflows do nothing except say so.

## release.yml: the program

[release.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/release.yml) builds the [zip for Windows](Tools-release-zip) and the [web page](Tools-release-web), and publishes both with the version's [text](Tools-release-versions).

It also runs after every merge, but then it publishes nothing. It only finds out whether the zip can still be built. Without that, you would learn it on the day of the release. A merge that cannot change the zip skips the build, by the same script that [CI uses](Work-ci-gate#can-this-change-break-anything).

Some of its lines look superfluous and are not:

- **`package` and `publish` name their conditions in full.** By default a job also looks at the jobs before it that were skipped. For a tag the job `changes` is skipped, so without the explicit condition a version would never be published.
- **Only downloading has a time limit,** for the same reason as in [the build jobs](Work-ci-jobs#installing-ubuntus-packages).
- **The job that publishes checks out only the script and the texts.** It has the right to write, so it gets as little code as possible.
- **Making the discussion may fail.** A release never waits for its discussion.

If the tagged commit has no text for this version, the workflow takes it from `main`. If there is none either, the release gets GitHub's list of pull requests. A release that already exists keeps a text that somebody typed there, unless the version has a text of its own.

## tour.yml: the video

[tour.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/tour.yml), called *Tour*, renders the [version's video](Tools-capture-video) with its voice, title, description and thumbnail, in about forty minutes. It puts them in the draft release *Video vX.Y.Z*.

The usual order is this. While a version is prepared, someone starts the workflow by hand and names the version. The user watches the result in the draft. If something is wrong, it is repaired and rendered again. When it is right, the user sets the tag *on that same commit*.

The tag starts the workflow once more. It reads in the draft from which commit the video was made. If that is the tagged one, it keeps the video, so the film that was approved is the one that is used. If it is another commit, or if there is any doubt, it renders again.

For a version that is already out, rendering would show today's program and not that version's. If its public release still holds a video, as that of v0.2.0 does, the workflow copies that one into the draft.

A draft is invisible to others, and its tag does not exist until it is published, which never happens.

At present the script behind it knows only the video of v0.2.0. For any other version it renders the old general tour, which will be removed together with the workflow's name.

## shorts.yml: the short films

[shorts.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/shorts.yml) renders the version's [shorts](Tools-capture-shorts) and puts them in the same draft. Each is rendered on a machine of its own, all at the same time. One takes about a quarter of an hour after the build.

If one of them fails, the others are still delivered. A run replaces only the shorts it rendered, and the section with the posting schedule. A version without a folder of shorts simply gets none.

## Who waits for whom

These workflows write to the same places, so the order matters.

| Runs | Rule | Because |
| --- | --- | --- |
| Two releases of one tag | One after the other | Both write the same release and may open its discussion |
| Two builds of a branch | Side by side | If one waited, a third could push it out, and that merge would never be tested |
| Two renders of one video | The newer replaces the older | Only the newest is worth watching |
| Video and shorts, while saving | One after the other | Both write the same draft |

## Starting one by hand

Go to *Actions*, choose the workflow and then *Run workflow*.

- ***Release* on a branch** builds a zip of that branch and keeps it with the run.
- ***Release* on a tag** publishes that version again, for instance because its text came later.
- ***Release* on `main`, with a tag filled in,** builds the web page of that version and adds it to its release.
- ***Tour* or *Shorts* on `main`, with a version,** renders for that version's draft. Without a version *Tour* writes a draft called *Video preview*.
