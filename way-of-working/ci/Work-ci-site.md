# What happens in Lab after a merge

Merging is not the end. When the checks of the merged state have finished, their results are put to use: the labs become playable on the web, the progress page gets a card, the measurements a new point. This page follows a merge to the website, and explains when a run may publish and why that is safe.

## Table of contents

- [From merge to website](#from-merge-to-website)
- [Four steps after the checks](#four-steps-after-the-checks)
- [One site, one publisher](#one-site-one-publisher)
- [What if a part is missing?](#what-if-a-part-is-missing)
- [Only main, and only as data](#only-main-and-only-as-data)
- [Why the rights are split](#why-the-rights-are-split)
- [Traps in publishing](#traps-in-publishing)

[Continuous integration](Work-ci) · [Documentation index](Home)

## From merge to website

```mermaid
flowchart LR
    Merge["a merge"] --> CI["CI on main:<br/>build, test, measure"]
    CI --> Point["add the experiment point"]
    CI --> Watch["watch: did it break?"]
    CI --> Gate{"newest commit, green and<br/>newer than the site,<br/>or a green rerun?"}
    Point --> Site["build and publish the site"]
    Gate -->|yes| Site
    Gate -->|no| Stop["publish nothing"]
    Tag["a version's tag"] --> Site
```

*Takeaway:* a merge publishes the site after its own checks, unless the site already shows it or something newer. A rerun that turns those checks green publishes it again, and so does a new version.

That takes about twenty minutes, nearly all of it CI. The labs are not built a second time for the website. It gets the very page that CI built and tested.

## Four steps after the checks

[after-ci.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/after-ci.yml) starts when a run of `main` has ended, whether it went well or not.

1. **`bench-data`** adds the run's measurements to the branch `bench-data`, from which the [experiment history](Tools-bench-history) is drawn.
2. **`windows-watch`** looks whether something failed, and opens or closes the issue "CI red on main" ([CI tools](Tools-ci)). It handles one run at a time, so that two runs never open the same issue twice.
3. **`newest`** decides whether this run may publish. A first run may if its commit is still `main`'s newest. If another merge came after it, it may only if it is green and [newer than what the site shows](#when-merges-follow-each-other-quickly). A rerun may if it ended green, [whatever came after it](#when-a-rerun-turns-green).
4. **`site`** publishes, if `newest` said yes. It also does so when the measurements failed: the labs matter more than a missing point.

If `newest` cannot find out what `main`'s newest commit is, a first run publishes nothing. The next merge makes that good.

### When merges follow each other quickly

A run of the checks takes about twenty minutes. If a new merge comes in more often than that, every run finds at its end that `main` has moved on. If each then left the publishing to the next one, nothing would be published until the merges stopped. That happened on 2026-12-22, and since [#1315](https://github.com/SMB-M87/Kinetra-Lab/pull/1315) a green run no longer has to be the newest: it has to be newer than the site.

What the site shows is read from the site itself. The front page names the commit that its labs were built from, and GitHub tells whether the run's commit comes after it. Three cases follow from that:

- **The run is newer than the site:** it publishes.
- **The site shows this commit or a later one:** the run publishes nothing, since it would add nothing.
- **The site's commit cannot be read, or is not in `main`'s history:** the run publishes and leaves a warning. The page of a version, for example, names no commit of `main`. One publication too many does no harm here, and one too few leaves the site behind.

Two runs that end close together may both get a yes, and the older may come last. It still does not take the site back, because every publication collects the newest green build at that moment, not its own.

The site is built from `main`'s newest commit. So the progress page can already list a merge whose checks are still running, while the labs on the front page always come from a green run.

### When a rerun turns green

The front page shows the labs from the newest *green* run. So when a merge's checks fail at first, the site goes online with an older build of the labs. Start the failed checks again and they pass: only then is there a newer build, and the site is published once more to show it.

This also happens when `main` has moved on. The newer merge may have changed only documentation and have no build of its own, or it may have published before the rerun was done. To keep the progress page from going back in time, a rerun too builds the site from `main`'s newest commit, not from its own. A rerun that fails or is cancelled brings no new build, so it publishes nothing.

## One site, one publisher

GitHub gives a project one website, and each publication replaces all of it. If two workflows each published their own part, each would wipe out the other's. So only [site.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/site.yml) publishes, and always everything:

| Address | What | From |
| --- | --- | --- |
| `/` | [The labs](Tools-release-web), as of the newest merge with a green build | The page that CI built |
| `/progress/` | [How far the next version is](Tools-progress), and what was merged since the last | Built on the spot |
| `/coverage/` | [Which lines the tests run](Tools-coverage) | The report that CI made |
| `/bench/` | [The experiments over time](Tools-bench-history) | The branch `bench-data` |

It runs in three cases: after the checks of a merge, after a new version, and when you start it by hand. After a version it is needed because the progress page counts from the newest tag.

Collecting, building and publishing are *one* job, and only one such job runs at a time. Were they separate, a slow run could pick up an old page, wait, and publish it over a newer one. A run that is waiting may be replaced by a newer one, since that one collects everything anew.

## What if a part is missing?

- **No measurements or no coverage report**: the site goes online without that part, and the progress page leaves out the link.
- **No fresh page of the labs**: a merge that only changes documentation builds none, so the last one stays. CI keeps these pages for 14 days. After that the page of the newest release takes its place.
- **Not even that**: nothing is published, and the site stays as it was. An empty front page would be worse than an old one.
- **GitHub Pages is switched off**: the run leaves a notice and stays green. How to switch it on is with [the web page](Tools-release-web#switching-the-site-on).

`main`'s coverage reports are kept for 90 days, so that the site does not lose the report after a quiet month.

## Only main, and only as data

Anyone can open a pull request, also from a copy of the repository in their own account. Its results must never end up on our site. So the workflow only accepts a run that was a push to `main` in *this* repository.

And even then the results are treated as something from outside. Each is unpacked in a folder of its own, and nothing in it is started. The page of the labs gets the commit and the time in its title, and a script from `main` first checks that these look like a commit and a time. A page that fails that check is thrown away, and the one before it is tried.

## Why the rights are split

`site.yml` is used by two others: `after-ci.yml` and `release.yml`. GitHub has a strict rule for that. If a workflow that is called asks for more rights than its caller has, it refuses to start, even when the part that needs them would be skipped.

That is why adding the measurements, the only step here that writes to the repository, is in `after-ci.yml` and not in `site.yml`. If you ever add a step that writes, put it in the caller too. A pull request will not warn you, since it never starts those workflows.

Adding a point has no queue. In a queue GitHub drops a waiting run when a newer one arrives, and its point would be lost. Two runs that add a point at the same moment sort it out themselves: the second is refused, fetches the first one's point and tries again.

## Traps in publishing

- **Each attempt gives its package another name.** GitHub's publishing step looks up the package by name and refuses when it finds two. With one fixed name every repeated run would fail on the package of the first attempt.
- **Publishing is tried twice.** The step looks for the package half a second after it was stored, and sometimes GitHub does not list it yet. It fails before anything has changed, so trying again is safe.
- **The site is always built from `main`**, also when a version started it, and with the whole history. The progress page needs the merges since the last tag.
