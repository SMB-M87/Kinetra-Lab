# When there is a new version, and what it holds

Not everything that is merged becomes a version. This page tells when there is one, how it is numbered, what a preview is, and what its text has to say. The steps themselves are in [making a version](Releases-making); why the user sets every tag is explained in Kinetra's [previews and releases](https://github.com/SMB-M87/Kinetra/wiki/Work-releases).

## Table of contents

- [When a version is made](#when-a-version-is-made)
- [Numbering](#numbering)
- [Previews](#previews)
- [The text of a version](#the-text-of-a-version)

[Releases and videos](Releases) · [Documentation index](Home)

## When a version is made

A version is made when its milestone is finished. It is always all of its parts for one commit: a numbered release with its text and its zip, a draft with the video and the shorts, and a README that shows that state.

- **It needs something new to see or to use:** a lab, a scenario, a behavior, a visible change, or a new way to look inside. Documentation, tests, tools and restructuring make no version of their own; they go along with the next one.
- **About a week apart, and at most one a day.** That is the aim, not a rule. It gives the user and others time to try a version and react in its discussion. What one day merged goes into one version.
- **Two milestones are open:** the version in the making and the one after it, with the same name in Lab and in Kinetra ([planning by version](https://github.com/SMB-M87/Kinetra/wiki/Work-github#planning-by-version)).

A merge to `main` puts nothing on the releases page. When it could change the zip, the zip is built as a check and stays with that run.

## Numbering

A tag looks like `v0.3.0`. A number that ends in `.0` is an official version, and everything in between is a preview on the way to the next:

```text
v0.2.0 → v0.2.1 → v0.2.2 → … → v0.2.7 → v0.3.0 → v0.3.1 → … → v0.9.x → v1.0.0
official  previews of the v0.3.0 sprint   official  previews …        official
```

- Previews count up from `.1`, one each time the user publishes one. The sprint ends in the next `.0`.
- There is no separate repair release. A fix to `v0.3.0` ships in the next sprint's first preview, `v0.3.1`.
- After `v0.9.x` comes `v1.0.0`; there is no `v0.10.0`.
- Every tag is new. A tag is never moved.

## Previews

A preview is the newest state as a whole, published only when the user says so ([what a preview is for](https://github.com/SMB-M87/Kinetra/wiki/Work-releases#previews)). It is marked *unofficial*. Compared with a version it has:

- **A text, just the same.** Before the user sets the tag, the commit holds `docs/releases/<tag>.md` with a clear title and what changed since the previous version. The [overview](Releases#versions) gets its row, marked as preview and unofficial.
- **No video and no shorts.** `release.yml` publishes the zip, the text and a discussion. The video workflows skip every tag that does not end in `.0` ([how](Tools-release#previews)).

## The text of a version

`docs/releases/<version>.md` is written before the tag and becomes the text of the release on GitHub ([release_text.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/release/release_text.sh)). Below it, folded, comes the list of the version's pull requests, grouped by label.

- **Write for a reader who was not there.** Plain language first: what is new, what you see, how to try it. Then a part for programmers: the mechanism, the choice that was made and why, what was measured, with links to the pages that explain it. That part can be skipped.
- **Tell only what changed** since the version before. The first version, `v0.1.0`, describes everything. The same holds for the video, so that somebody who saw the last one can follow every change.
- **Write links as whole addresses** to files on `main`, `https://github.com/SMB-M87/Kinetra-Lab/blob/main/...`. In a release a relative link leads nowhere. When the release is published they are pointed at its tag, so they keep showing the state the text describes. Here and in the wiki they follow `main`.
- **Start with the title** `# Kinetra-Lab <version>`. The release takes it as its name, and its text begins below it.
- **Name the known gaps.** A gap from [the newcomer test](Releases-newcomer-test) that was filed instead of closed is named in the text, with its issue.
