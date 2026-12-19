# External dependencies

Kinetra-Lab consumes the reusable Kinetra engine as a Git submodule in `Kinetra/`. This page explains how the submodule and the build fit together, and gives the manual Git steps for changing the engine, moving Lab's pointer and receiving published changes.

## Table of contents

- [How Lab consumes Kinetra](#how-lab-consumes-kinetra)
- [Rules for changes across both repositories](#rules-for-changes-across-both-repositories)
- [Change Kinetra from inside Lab](#change-kinetra-from-inside-lab)
- [Change Kinetra in a standalone checkout](#change-kinetra-in-a-standalone-checkout)
- [Build against an unpublished checkout](#build-against-an-unpublished-checkout)
- [Receive published Lab changes](#receive-published-lab-changes)
- [Put the submodule on Kinetra main](#put-the-submodule-on-kinetra-main)

[Parent guide](Project-overview) · [Documentation index](Home) · [Agent rules](Work-agent-guide)

Directory guides: [Kinetra](https://github.com/SMB-M87/Kinetra/blob/main/README.md).

## How Lab consumes Kinetra

Kinetra-Lab and Kinetra have separate Git histories. A Lab commit records one exact Kinetra commit (the submodule pointer), not a branch. The root CMake project builds whatever is checked out in `external/Kinetra`, or the checkout named by `KINETRA_SOURCE_DIR`; no installed package is needed. Which targets Lab links is described in the [system architecture](Shared-architecture#build-boundaries).

```mermaid
flowchart LR
    LabCommit["Lab commit"] -->|records| Pointer["Kinetra commit ID: the submodule pointer"]
    Pointer -->|git submodule update checks out| Checkout["external/Kinetra working tree"]
    Checkout -->|default KINETRA_SOURCE_DIR| Build["Lab CMake build"]
    Other["Other local Kinetra checkout"] -.->|KINETRA_SOURCE_DIR override| Build
    Checkout -->|commit and push on a Kinetra branch| Remote["Kinetra repository"]
    Remote -->|git fetch, then switch| Checkout
```

*Takeaway:* the build compiles the checked-out sources; editing `external/Kinetra` publishes nothing and does not move Lab's pointer. Only a commit in Kinetra publishes engine code, and only a Lab commit (`git add external/Kinetra`) moves the pointer. A sibling `../Kinetra` checkout is independent of both.

When Kinetra sources change, rebuilding Lab rebuilds the affected engine targets automatically. Lab's CTest runs only Lab tests; run Kinetra's own tests in Kinetra. Use a fresh build directory when switching source checkouts. Generated build outputs and downloaded build dependencies do not belong in this directory.

## Rules for changes across both repositories

The order of branches, pushes, pull requests and merges is defined in [Git with the engine submodule](Work-agent-guide#git-with-the-engine-submodule) and in the Kinetra workflow's [changes across Kinetra and Lab](https://github.com/SMB-M87/Kinetra/wiki/Work-workflow#changes-across-kinetra-and-lab). In short: commit the engine change in Kinetra on its own branch, push it and open its pull request, then commit the pointer in Lab. The Lab pull request links the Kinetra one, and Kinetra merges first with a merge commit. The steps below are those rules as commands.

Inspect `git status` in both repositories before switching branches or updating the submodule, and preserve local work first. Stage explicit paths only.

## Change Kinetra from inside Lab

The submodule normally sits on a detached HEAD. Create a Kinetra branch before editing engine code; keep application changes in Lab.

```sh
git -C external/Kinetra switch -c <type>/<topic>
```

The submodule fetches over HTTPS. To push engine branches with an SSH key, let Git rewrite only the push URL, once per machine:

```sh
git config --global url."git@github.com:".pushInsteadOf "https://github.com/"
```

Edit `external/Kinetra`, then build and test the changed areas, in the engine and in Lab against the same sources, at the targeted level: Lab's table in [verification in Lab](Work-agent-guide#verification-in-lab), Kinetra's in [choosing targeted tests](https://github.com/SMB-M87/Kinetra/wiki/Tools-testing#choosing-targeted-tests). The Full level is the pull requests' CI, graphics cases included; run `ci`, `headless`, `graphics` or `windows` locally only to reproduce a CI failure.

```sh
cmake --build --preset dev --target <targets>
ctest --preset dev -R '<regex>'
```

Commit the engine change in Kinetra, push its branch and open the Kinetra pull request:

```sh
git -C external/Kinetra status
git -C external/Kinetra add <engine files>
git -C external/Kinetra commit -m "<type>(<scope>): <summary>"
git -C external/Kinetra push -u origin <type>/<topic>
```

Then commit the pointer on a Lab branch, together with any application changes, push it and open the Lab pull request that links the Kinetra one:

```sh
git diff --submodule=log external/Kinetra
git add external/Kinetra
git commit -m "<type>(<scope>): <summary>"
git push -u origin <type>/<topic>
```

The Lab pull request merges with the pointer at the Kinetra branch commit it was verified with, after the Kinetra pull request merged. Right after, Kinetra's `lab-pointer` workflow opens a separate pointer-only pull request, so Lab `main` records a commit on Kinetra `main` again, and GitHub merges it once CI passes ([rule](Work-agent-guide#git-with-the-engine-submodule), [tool](https://github.com/SMB-M87/Kinetra/wiki/Tools#lab_pointersh)). Only when that workflow failed, [put the submodule on Kinetra main](#put-the-submodule-on-kinetra-main) by hand. The branch commit stays reachable after a merge-commit merge, but it is not the tip of `main`, so until then a submodule on `main` shows as modified. Never push that move onto the reviewed Lab pull request: its CI would run again. While the Kinetra pull request is still in review and its branch moves, the Lab branch does follow it with a pointer commit. A Kinetra squash is not allowed; if one happened anyway, its branch commit can become unreachable, so the Lab pull request's own pointer moves to the squashed commit before it merges, and its CI runs again.

## Change Kinetra in a standalone checkout

Develop, test, commit and push the engine branch in the standalone Kinetra repository, and open its pull request. Then select that commit in Lab's submodule and continue with the pointer commit above:

```sh
git -C external/Kinetra fetch origin
git -C external/Kinetra switch --detach origin/<type>/<topic>
cmake --workflow --preset ci
git diff --submodule=log external/Kinetra
```

Fetching alone does not change the checked-out engine, and pushing Kinetra alone does not update Lab.

## Build against an unpublished checkout

To try unpublished engine work from a sibling checkout, configure a separate build directory with an override:

```sh
cmake -S . -B build-local-core -DCMAKE_BUILD_TYPE=Release -DKINETRA_SOURCE_DIR=../Kinetra
cmake --build build-local-core --parallel
ctest --test-dir build-local-core --output-on-failure
```

The override does not move the submodule pointer, and the presets always use `external/Kinetra`. Before pushing Lab, select the pushed Kinetra commit in `external/Kinetra` and verify the normal build. If `build/` used an override before, restore it with `-DKINETRA_SOURCE_DIR="$PWD/external/Kinetra"` when configuring.

## Receive published Lab changes

Preserve local changes, pull, then check out the engine commit that Lab records:

```sh
git pull --ff-only
git submodule update --init --recursive
git submodule status
cmake --workflow --preset dev
```

In `git submodule status`, a leading space means the checkout matches Lab's recorded commit, `-` means uninitialized, and `+` means a different commit is checked out. `git submodule update` selects Lab's recorded commit, not the latest Kinetra `main`. Lab application changes never flow into Kinetra; make reusable engine changes in Kinetra and publish them there.

## Put the submodule on Kinetra main

`git submodule update` checks out the commit that Lab records, not a branch, so `external/Kinetra` normally sits on a detached HEAD. That is the intended state: the build uses exactly the engine Lab was tested with. A branch is only needed to commit in Kinetra ([above](#change-kinetra-from-inside-lab)) or to follow Kinetra's `main`.

To put the submodule on Kinetra's `main`, check that it has no local work, then switch and pull:

```sh
git -C external/Kinetra status
git -C external/Kinetra switch main
git -C external/Kinetra pull --ff-only
git submodule status
```

If the pull asks for SSH authentication, the clone still has the old SSH URL: run `git submodule sync --recursive` once to take the HTTPS URL from `.gitmodules`.

In lazygit: in the Lab repository, open the *Submodules* tab of the Files panel (`]` cycles the tabs) and press Enter on `external/Kinetra`. In its Branches panel (`3`), select `main`, check it out with space and pull with `p`. Esc returns to Lab.

Switching usually moves the checkout away from the recorded commit, even when that commit is already in `main`: after a merge-commit merge, the tip of `main` is the merge commit, not the commit Lab records. `git submodule status` then shows `+`, and `git status` in Lab shows `modified: external/Kinetra (new commits)`. Pick one:

| Goal | Action |
| --- | --- |
| Keep Lab's recorded engine | `git submodule update external/Kinetra`, which returns to the recorded commit on a detached HEAD. Being on `main` locally changes nothing for others |
| Record Kinetra `main` in Lab | Commit the pointer on a Lab branch, push it and open a Lab pull request, as below |

Record the pointer only when the submodule is on a commit that is already on `origin/main`: `git -C external/Kinetra status -sb` must show `## main...origin/main` without `[ahead N]`. Then no Kinetra pull request is needed:

```sh
git switch -c build/<topic>
git diff --submodule=log external/Kinetra
git add external/Kinetra
git commit -m "build: update Kinetra to its main"
git push -u origin build/<topic>
```

Open the pull request with `gh pr create`. It is a pointer-only pull request: it merges once CI passes. After a Kinetra merge, Kinetra's `lab-pointer` workflow opens this pull request itself; do it by hand only when that workflow failed. CI runs only the docs check when Kinetra changed only Markdown, `docs/`, `.agents/`, `.claude/`, `.github/` or `tools/` between the two pointers, which Lab's build does not read (`git -C external/Kinetra diff --name-only <old> <new>` shows what changed); otherwise the full CI runs. A pointer to a Kinetra branch commit, for a Lab pull request that verifies an engine change in review, is not a pointer-only pull request: CI warns *Pointer not on Kinetra main*, runs in full, and the author verifies and reviews the change against the recorded engine commit, then merges after Kinetra. In lazygit, stage `external/Kinetra` in the Lab Files panel with space, commit with `c` and push with `P`, after creating the branch in the Branches panel with `n`. Stage the pointer on purpose: a moved submodule is easy to commit by accident together with other Lab changes.
