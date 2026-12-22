# The progress page

How far is the next version, and what has been done since the last one? The [progress page](https://smb-m87.github.io/Kinetra-Lab/progress/) answers that for anyone, without a GitHub account. It opens with the version in the making, then shows the videos and the newest clips, every change that was merged, and one line for each earlier version. It is rebuilt after every merge.

## Table of contents

- [What the page shows](#what-the-page-shows)
- [Where the plan comes from](#where-the-plan-comes-from)
- [How it is published](#how-it-is-published)
- [The root shows main](#the-root-shows-main)
- [Build the page locally](#build-the-page-locally)
- [Changing this tool](#changing-this-tool)

[Windows release and web page](Tools-release) · [Tools](Tools) · [Documentation index](Home)

## What the page shows

From top to bottom:

**The version in the making.** What the version is about, a bar with how many of its issues are done, what is being worked on at this moment, and one line for each version after it. [Where the plan comes from](#where-the-plan-comes-from) tells how the page knows.

**The videos.** The videos from the README's row, newest first. Each is a picture that links to YouTube.

**The newest clips.** The twelve clips of Lab and Kinetra that changed last. Those that are newer than the last version are marked *new*.

**Merged since the last version.** One card per pull request, from both repositories, grouped by day in UTC. Only the newest day is open; click another to unfold it. A card has the title and two or three sentences from the start of the description, usually from *What and why*. So the first lines of a pull request are worth some care: this is where people read them. A pull request that only moves Lab to a newer Kinetra has no card. The changes in Kinetra that it brings in are shown instead.

**Earlier versions.** One line each: a link to the release, its date, and how many pull requests it took in.

In the bar at the top are links to the [test coverage](Tools-coverage) and the [experiment results](Tools-bench-history). Each appears only when that part of the site was really built, so no link leads nowhere.

The launcher's own web page links here: *What is new*, in the upper right corner. That link disappears with your first key, click or touch, so it never covers a lab. It does not appear at all when an address opens a lab directly.

## Where the plan comes from

Nobody keeps this page by hand. It reads what the [planning](https://github.com/SMB-M87/Kinetra/wiki/Work-github-planning) already holds, so to change the page you change the source:

| On the page | Comes from |
| --- | --- |
| Which version is in the making | Lab's lowest open milestone above the last version |
| What a version is about | The first sentence of its milestone's description in Lab |
| *n of m issues done* | The closed and open issues of that milestone, Lab's and Kinetra's added up |
| Being worked on now | The open issues with the label `now`, in both repositories |
| The videos | The README's row: a picture in `docs/media/` that links to `youtu.be` |

So begin a milestone's description with a sentence that a stranger understands. Two kinds of `now` issue are left out: a parent, because its steps are issues themselves, and the sprint log. Open pull requests are left out too, since each soon becomes a card.

The page is a snapshot. An issue that closes without a merge shows only after the next build.

If GitHub does not answer, the page is still made and the run leaves a warning. A card without its text keeps a number and a link. A repository whose plan cannot be read is missing from the counts, and with no plan at all the first block is left out.

## How it is published

The page is one of four parts of the site: the labs themselves, this page, the coverage report and the experiment history. GitHub replaces the whole site each time, so all four go online together, after the checks of a merge have finished and after each new version. [After a merge](Work-ci-site) describes that, and what happens when a part is missing.

## The root shows main

At the root of the site you play the newest merge of `main`. [The web page](Tools-release-web#which-version-you-see) tells which build that is.

[main_page.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/progress/main_page.py) puts the commit and the time of the build into the title and into a line in the corner. It first checks that both look as they should, because they come from outside.

If you want someone to try new work, give them that address and at most three things to look at.

## Build the page locally

```bash
python3 -B tools/progress/build_page.py --out /tmp/site/progress
python3 -m http.server -d /tmp/site   # then open http://localhost:8000/progress/
```

Your checkout needs the whole history with all tags, because the script counts from the last version: `git fetch --unshallow --tags`. The GitHub CLI, `gh`, must be able to read both repositories. Count on more than a minute, because the script asks GitHub for each merged pull request separately.

## Changing this tool

The page is plain HTML with its style inside, in the launcher's slate blue, light or dark as the browser prefers. Three rules:

- **No scripts on the page.** It only shows text and pictures, and the browser folds the days by itself (`<details>`).
- **Escape everything that comes from GitHub** (`html.escape`). Anyone can write the title of a pull request or an issue, and it must never become part of the page's code.
- **Try a change to `site.yml` on a branch only after the user agrees.** Starting that workflow by hand really publishes.

The tests, `kinetra_progress_page`, build two small repositories in a temporary folder and read made-up pull requests, milestones and issues, so they need no network:

```sh
python3 -B -m unittest discover -s tools/progress/tests
```
