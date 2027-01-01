# Continuous integration in Kinetra-Lab

Every change to this project is checked by GitHub's computers before it is merged, and again after. The same computers publish the website, make the releases and keep the wiki current. This page follows a change through all of that. Its subpages explain each part and, above all, *why* it is built the way it is. Read the one that concerns you before you change a workflow, so that you do not bring back a fault that somebody already found.

## Table of contents

- [The way of a change](#the-way-of-a-change)
- [All workflows](#all-workflows)
- [Rules for every workflow](#rules-for-every-workflow)
- [ci.yml](#ciyml)
- [after-ci.yml](#after-ciyml)
- [site.yml](#siteyml)
- [release.yml](#releaseyml)
- [video.yml and shorts.yml](#videoyml-and-shortsyml)
- [Housekeeping](#housekeeping)

[Documentation index](Home) · [Agent rules](Work-agent-guide) · [Windows](Shared-windows) · [CI tools](Tools-ci) · [Release tools](Tools-release)

Subpages: [What a pull request must pass](Work-ci-gate) · [The build jobs](Work-ci-jobs) · [Compiler caches](Work-ci-gate-caches) · [After a merge](Work-ci-site) · [Release and video workflows](Work-ci-release) · [Housekeeping workflows](Work-ci-housekeeping)

## The way of a change

```mermaid
flowchart LR
    PR["pull request"] --> Quick["quick inspections"]
    Quick -->|"only text"| Light
    Quick -->|"code"| Build["build and test:<br/>Linux, Windows, web"]
    Build --> Light{"checks"}
    Light -->|green| Main["merged into main"]
    Main --> Slow["everything again,<br/>with the slow tests"]
    Slow --> Site["website"]
    Main -.->|"a version's tag"| Release["release"]
```

*Takeaway:* the quick and decisive checks come before the merge, the slow ones after it.

You open a pull request. First come a few inspections that need no build: are the links right, is there no stray mathematics, no comment in the code? If you only changed text, that is all.

If you changed code, the project is built and tested on Linux, on Windows with two compilers, and for the browser. One light, `checks`, sums it up. Only when it is green can the change be merged. Changes that belong together may first be collected on a shared branch; they are then [built there after each step](Work-ci-gate#a-step-of-a-merge-train).

After the merge `main` is tested once more, now with the slow tests too: memory errors, damaged input files, very long games. If something breaks there, the fault is already in `main`. A script then opens an issue, and the repair goes before other work.

About twenty minutes after the merge the website shows the new state. A release comes only when the user sets a tag.

## All workflows

They are in [.github/workflows](https://github.com/SMB-M87/Kinetra-Lab/tree/main/.github/workflows).

| Workflow | Starts | Does |
| --- | --- | --- |
| `ci.yml` | At every pull request and merge | [Tests the change](Work-ci-gate) |
| `after-ci.yml` | When the tests of `main` have ended | [Puts the results to use](Work-ci-site) |
| `site.yml` | Called by others, or by hand | [Publishes the website](Work-ci-site#one-site-one-publisher) |
| `release.yml` | At a merge and at a tag | [Builds, and at a tag publishes](Work-ci-release) |
| `video.yml`, `shorts.yml` | At a tag, or by hand | [Render the films](Work-ci-release#videoyml-the-video) |
| `record.yml` | At a pull request | [Checks its description](Work-ci-housekeeping#the-record) |
| `labeler.yml` | At a pull request | [Gives labels](Work-ci-housekeeping#labels) |
| `wiki-history.yml` | At a merge, and hourly | [Updates this wiki](Work-ci-housekeeping#keeping-the-wiki-current) |
| `alert-mirror.yml` | Daily, and after an analysis | [Makes issues of security warnings](Work-ci-housekeeping#security-warnings-as-issues) |
| `prune-branches.yml` | Weekly | [Removes unused branches](Work-ci-housekeeping#empty-branches) |
| `discussion.yml` | By hand | [Posts for an agent](Work-ci-housekeeping#posting-in-discussions) |
| `evo-acts.yml` | By hand | [Measures what Evo's creatures do for each other, or any experiment files](Work-ci-housekeeping#measuring-evos-acts) |
| `dotio-agent.yml` | By hand | [Trains the agent that plays Dotio](Work-ci-housekeeping#training-dotios-agent) |

## Rules for every workflow

A workflow has rights on the repository and executes code from many hands. These rules, the same as [Kinetra's](https://github.com/SMB-M87/Kinetra/wiki/Work-automation#triggers-and-tokens), limit what can go wrong:

- **As few rights as possible.** A workflow that writes with its own token gives itself nothing at the top (`permissions: {}`) and grants each job what it needs. A job that someone adds later then starts with nothing. The other workflows may only read, and a single job gets more where it must.
- **A caller grants what the called workflow needs.** GitHub refuses to start it otherwise.
- **Building blocks of others are fixed to one commit,** with the version as a comment behind it. A version's name can be moved to other code; a commit cannot. GitHub's own building blocks may use a version's name.
- **Nothing from outside becomes a command.** A title or a description reaches a script as data, never as part of a line that is executed.

`test_workflow_hardening.py` in [tools/ci](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/ci/tests) guards the rights and the fixed commits, and a program called actionlint reads the workflows for mistakes when one changes.

## ci.yml

The tests themselves. [What a pull request must pass](Work-ci-gate) explains the light `checks`, the quick inspections, how CI decides that a change needs no build, and why a step of a merge train is built only after its merge. [The build jobs](Work-ci-jobs) goes through Linux, Windows, the web page and the measurements, with the traps in each.

## after-ci.yml

Starts when a run of `main` has ended. It keeps the measurements, opens or closes the issue "CI red on main", and lets the website be published when the run brings something newer. [After a merge](Work-ci-site) follows it step by step.

## site.yml

Publishes the whole website: the labs, the progress page, the coverage report and the experiment history. GitHub replaces the site as a whole each time, so this is the only workflow that may publish. [One site, one publisher](Work-ci-site#one-site-one-publisher).

## release.yml

Builds the program for Windows and the web page. At a merge that is only a trial; at a tag it becomes a release. [Release and video workflows](Work-ci-release#releaseyml-the-program).

## video.yml and shorts.yml

Render the films about a version and put them in a draft that only we can see. The user watches them and posts them by hand. [Release and video workflows](Work-ci-release#videoyml-the-video).

## Housekeeping

Labels, descriptions, the wiki, security warnings, branches and posts each have a small workflow of their own. [Housekeeping workflows](Work-ci-housekeeping).
