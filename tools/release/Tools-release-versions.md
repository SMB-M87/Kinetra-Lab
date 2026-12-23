# What a version publishes

A version of this project is a tag in Git, such as v0.2.0. Setting it starts several workflows, and together they put up a release: a program to download, a text on what is new, and a place to talk about it. This page lists what appears where, and how to repair it when something is missing. The steps to *make* a version are on [the releases page](Releases#making-a-version).

## Table of contents

- [On the release](#on-the-release)
- [In the video draft](#in-the-video-draft)
- [The list of pull requests](#the-list-of-pull-requests)
- [What a preview gets](#what-a-preview-gets)
- [Repairing a release](#repairing-a-release)
- [Changing the scripts](#changing-the-scripts)

[Windows release and web page](Tools-release) · [Documentation index](Home)

## On the release

| Part | What it is | Made by |
| --- | --- | --- |
| The text | What is new and why, from `docs/releases/<version>.md`, with the pull requests folded below it | `release_text.sh` |
| `Kinetra-Lab-windows-x64.zip` | The program for Windows, built from exactly the tagged commit | `release.yml` |
| `Kinetra-Lab-web.zip` | That version's web page | `release.yml` |
| The discussion | A copy of the text in *Announcements*, where people can react | `release.yml` |

The discussion never holds up a release. If it cannot be made, the workflow leaves a warning, and the user can add one on the release's page. A text that is too long for a discussion goes in without its list of pull requests and with a link to the release.

Kinetra has no version number of its own. The tag records which commit of Kinetra it was built with:

```sh
git ls-tree v0.2.0 external/Kinetra
```

## In the video draft

A version's videos do not hang on the release. They wait in a *draft*, *Video vX.Y.Z*, until the user has watched and posted them. A draft is never published: only people who may change the repository see it, and nobody gets a message about it.

| Part | What it is | Made by |
| --- | --- | --- |
| `kinetra-lab-video.mp4` | The [version's video](Tools-capture-video); loose shots under their own names while it is unfinished | `video.yml` |
| Its title, description, transcript and thumbnail | What the upload to YouTube needs; the chapters are in the description | `video.yml` |
| `NN-slug.mp4` and `NN-slug-cover.png` | The [shorts](Tools-capture-shorts), each with a cover | `shorts.yml` |
| The text | What to paste where, and the posting schedule | Both |

Two workflows write the same draft. Each has a section of its own in the text and replaces only that and its own files, so they never overwrite each other. Each section names the commit it was rendered from. The sections are called `video` and `shorts`; in an older draft the first is still called `tour`, and is read as the video. The commit is how the workflow recognizes, when the tag comes, that the approved video belongs to the tagged commit.

You may delete a draft. The next tag then simply renders the video again.

## The list of pull requests

GitHub can list all pull requests since the last version. The [labels](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/release.yml) decide in which group each one lands. It goes to the first group that takes it:

| Group | Takes |
| --- | --- |
| New in the labs | Labels of a lab, of shared code or of the launcher |
| Engine | `with-kinetra`, given when Lab moves to a newer Kinetra, and labels of Kinetra's parts |
| Fixes | `bug` |
| CI and tools | Labels of tools, tests, build and release |
| Documentation | `documentation` |
| Other changes | The rest |

A fix in a lab counts as a fix, and a page about a lab as documentation. For that reason the first two groups leave out everything labeled `bug` or `documentation`.

A workflow gives the labels, from the files a pull request changes and the name of its branch ([details](Work-ci-housekeeping#labels)). It only adds labels. If one is wrong, take it off by hand.

## What a preview gets

Between two official versions there can be previews, such as `v0.2.1`. Any version whose last number is not 0 is one. A preview gets the zip, the web page, the text and the discussion, and GitHub marks it *Pre-release*. The link to the *latest* version in the README keeps pointing at the last official one.

A preview gets no videos; the next official version's video shows everything that is new. The video workflows skip its tag with a notice.

## Repairing a release

**The text came too late.** If a version has no text when it is tagged, its release gets only the list of pull requests. Write `docs/releases/<version>.md` and merge it. Then start the *Release* workflow by hand and choose *the tag* under *Use workflow from*. The workflow takes the text from `main` when the tag has none, and updates the release and its discussion.

**The release already exists,** because you made it on GitHub's page or an earlier run did. It gets the zip, the title and the version's text. A text that you typed on GitHub is replaced only by a version's own page, never by the bare list.

**The tag is old.** A workflow started on a tag runs as it was at that tag, with the faults it had then. The oldest versions, up to `v0.2.1`, cannot update a text this way. Do it from a checkout of `main`:

```sh
tools/release/release_text.sh --pull-requests v0.2.1 > notes.md
gh release edit v0.2.1 --title "Kinetra-Lab v0.2.1" --notes-file notes.md
```

## Changing the scripts

- **`release_text.sh`** makes the text. Try it with `tools/release/release_text.sh v0.1.0`; with `--pull-requests` it asks GitHub for the list, and the tag has to exist there. The workflows check out only `tools/release` and `docs/releases` for it, so it cannot use other files.
- **`video_draft.sh`** writes the draft, and **`video_draft.py`** its text, one section per workflow. A new kind of video gets a section of its own.
