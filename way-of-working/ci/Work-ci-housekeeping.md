# Workflows that keep Kinetra-Lab tidy

Besides building and publishing, a number of small workflows keep the project tidy. They give labels, look after the wiki, remove forgotten branches and turn security warnings into issues. Each does one thing. This page tells what that is, when it happens, and what to watch out for.

## Table of contents

- [At every pull request](#at-every-pull-request)
- [The record](#the-record)
- [Labels](#labels)
- [Keeping the wiki current](#keeping-the-wiki-current)
- [Security warnings as issues](#security-warnings-as-issues)
- [Empty branches](#empty-branches)
- [Posting in Discussions](#posting-in-discussions)
- [Training Dotio's agent](#training-dotios-agent)
- [Measuring Evo's acts](#measuring-evos-acts)

[Continuous integration](Work-ci) · [Documentation index](Home)

## At every pull request

Two workflows look at each pull request, besides the [tests](Work-ci-gate): the *record* and the *labels*. GitHub requires neither of them.

Most of the scripts are Kinetra's. Lab runs them from the Kinetra commit it uses, so both repositories follow the same rules, and a newer script arrives when Lab moves to a newer Kinetra. If you change the workflow for the wiki, the alerts or the branches, the pull request runs it once as a rehearsal that changes nothing.

## The record

[record.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/record.yml) checks that a description tells what a later reader needs. All required sections have to be there. It also warns when a commit made by an agent does not name its session.

You can check it before you push. Put your description in a file:

```sh
python3 -B external/Kinetra/tools/check_record.py --body FILE --range origin/main..HEAD
```

It is a workflow of its own because it also runs when you edit the description. As a part of CI, each correction of a sentence would start a full build. GitHub does not require it, but our merge script refuses while it is red. Pull requests made by automation pass without a record.

The description is read as data and never pasted into a command. Otherwise a clever text could run as a program.

## Labels

[labeler.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/labeler.yml) gives labels by [these rules](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/labeler.yml): one for each part whose files changed, `with-kinetra` when Lab moves to another Kinetra, and `bug`, `enhancement` or `documentation` from the name of the branch (`fix/`, `feat/`, `docs/`). The labels group the [list of pull requests](Tools-release-versions#the-list-of-pull-requests) in a release.

It only adds, so a label you gave by hand stays. The rules come from the pull request itself, so a change to them already applies to the pull request that makes it.

The documentation of this action suggests the trigger `pull_request_target`. Do not use it here: in this repository such runs failed at the start every time.

## Keeping the wiki current

[wiki-history.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/wiki-history.yml) publishes what you are reading. The pages are written on the branch `wiki`. A few others stay with the code on `main`. The workflow brings both together in GitHub's wiki.

It also clears up `main`. A design that has been carried out, or dropped, moves to the wiki as history. The workflow then opens a pull request that removes the file and turns every link to it toward the wiki. That one merges by itself when CI passes.

It runs after each push to `main`, after a good check of the branch `wiki`, and every hour to catch up on what failed. GitHub switches the hourly run off when nothing happens in the repository for 60 days; the other two keep working.

It needs a secret, `WIKI_TOKEN`. A pull request that is opened with a workflow's ordinary rights starts no CI, so it could never be merged. The token belongs to this repository only and may write its contents and pull requests. The wiki itself is written with the ordinary rights.

## Security warnings as issues

CodeQL, a service of GitHub, reads the code for security faults. Agents cannot read its warnings. [alert-mirror.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/alert-mirror.yml) therefore makes an issue for each open warning on `main`, with the milestone of the version in the making. It closes the issue when the warning is gone.

It never dismisses a warning; only the user does that. Code of others in `third_party/` is left out, and so is Kinetra, which mirrors its own.

It runs after each analysis of `main` and once a day. Every run looks at all warnings, so a missed one is made up for.

## Empty branches

A branch disappears when its pull request is merged. But sometimes one is made and never used, and agents cannot delete branches. [prune-branches.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/prune-branches.yml) does it once a week.

It is careful. A branch goes only when *all* of this holds: it has no commit of its own, it is not protected, no open pull request uses it, and its last commit is more than seven days old.

Started by hand it only shows what it would do, unless you turn `dry_run` off.

## Posting in Discussions

An agent can read GitHub's Discussions but not write there. It can start [discussion.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/discussion.yml), which posts for it:

```sh
gh api -X POST repos/<owner>/<repo>/actions/workflows/discussion.yml/dispatches -f ref=main \
    -f inputs[action]=comment -f inputs[target]=v0.2.0 -F inputs[text]=@review.md
```

The post appears under the name `github-actions[bot]`, never under a person's. The run tells who started it and links to the post. Kinetra has the same workflow; keep the two alike.

## Training Dotio's agent

[dotio-agent.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/dotio-agent.yml) lets the computer that plays Dotio look for better settings. A training may take up to five hours, so it runs on GitHub's machines and only when someone starts it. Afterwards the run shows a table that compares the result with a player that stands still and one that only flees. The same workflow can also play the rounds of the [player that looks ahead](Dotio-agent#looking-ahead), divided over eight machines. Nothing changes in the game until someone puts the new weights into it with a pull request. [Training the agent](Dotio-agent-training) explains the choices.

## Measuring Evo's acts

Does a tribe do better when its creatures [look after each other](Evo-family-and-bonds-acts)? One seed cannot tell. [evo-acts.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/evo-acts.yml), called *Evo acts*, plays seven kinds of world over the same seeds with [observe_seeds.py](Tools-evo_observe): `none` without bonds, `one-parent` and `two-parents` without acts, and with two parents `near`, `share`, `call` and `all`. It runs only when someone starts it, and you choose the seeds, the length of a run and the world. [What it showed](Evo-findings-bonds) on eight seeds of two hours has a page of its own.

The run shows a summary for each kind, and keeps all recordings for 30 days in the artifact `evo-acts`. Look first whether `none` and `one-parent` are equal for every seed. They must be, since bonds alone change nothing, so a difference means that the measurement is wrong. Everything runs in one job, because building Evo takes longer than playing the seeds.

The same workflow plays any other study of Evo. Fill in `experiments` with [experiment files](Tools-evo_observe-experiments) or folders of them, and those take the place of the seven worlds. Evo is then built once, the seeds are shared between `parts` jobs, and a last job brings them together. It shows the findings and the [fates of the worlds](Tools-evo_observe-studies#which-tribe-lasts-and-how-far-does-a-family-come) in its log and in the summary. The recordings are kept for 30 days. Try a study with `experiment_seconds` at 60 first: that takes minutes and shows whether every world can be played.
