# How Kinetra-Lab uses the engine

Kinetra-Lab does not contain the engine it runs on. It points to one exact state of another repository, Kinetra, and builds that along with its own code. This page explains how that pointer works, what to do when you get a new version of Lab, and how to try an engine you are still working on.

## Table of contents

- [How Lab consumes Kinetra](#how-lab-consumes-kinetra)
- [Receive published Lab changes](#receive-published-lab-changes)
- [Build against an unpublished checkout](#build-against-an-unpublished-checkout)
- [Changes across both repositories](#changes-across-both-repositories)

[Parent guide](Project-overview) · [Documentation index](Home) · [Agent rules](Work-agent-guide)

Subpages: [Changing the engine from Lab](Shared-external-git)

## How Lab consumes Kinetra

In the folder `external/Kinetra` lies a complete copy of the engine's repository. Git calls this a *submodule*. Lab does not store those files; it records only the number of one commit, the *pointer*. So everyone who checks out the same version of Lab gets exactly the same engine, also a year later.

```mermaid
flowchart LR
    LabCommit["A commit of Lab"] -->|records| Pointer["The pointer:<br/>one commit of Kinetra"]
    Pointer -->|git submodule update| Checkout["external/Kinetra"]
    Checkout -->|by default| Build["Lab's build"]
    Other["Another checkout<br/>of Kinetra"] -.->|KINETRA_SOURCE_DIR| Build
    Checkout -->|commit and push| Remote["Kinetra's repository"]
    Remote -->|fetch and switch| Checkout
```

*Takeaway:* the build compiles whatever lies in `external/Kinetra`, not what the pointer says. The two are the same only after `git submodule update`.

Three things follow, and each surprises someone sooner or later:

- **Editing files in `external/Kinetra` publishes nothing.** Your build uses them at once, but others get them only after a commit in Kinetra *and* a commit in Lab that moves the pointer.
- **A new commit in Kinetra changes nothing in Lab** until somebody moves the pointer. After each merge there a workflow opens a pull request that does so.
- **A Kinetra folder beside Lab is a different copy.** What you do there does not show up in `external/Kinetra`.

When engine files change, building Lab rebuilds what is needed. Lab's tests are only Lab's; the engine's run in Kinetra. Use a fresh build folder when you switch from one checkout of the engine to another. Which parts of the engine Lab links is in [build targets](Shared-architecture-targets).

## Receive published Lab changes

Save your own changes first, then:

```sh
git pull --ff-only
git submodule update --init --recursive
git submodule status
cmake --workflow --preset dev
```

Do not skip the second line. A pull moves the pointer but not the files, and you would build new labs on an old engine.

`git submodule status` shows whether they agree, by the first character on the line: a space means that the folder is at the recorded commit, `-` that it has not been filled yet, and `+` that it is at another commit.

After an update the submodule is on a *detached HEAD*: at a commit, not on a branch. That looks alarming and is how it should be. You need a branch there only to commit in Kinetra.

## Build against an unpublished checkout

You are working on the engine in a folder of its own and want to see it in a lab, before you commit anything:

```sh
cmake -S . -B build-local-core -DCMAKE_BUILD_TYPE=Release -DKINETRA_SOURCE_DIR=../Kinetra
cmake --build build-local-core --parallel
ctest --test-dir build-local-core --output-on-failure
```

The separate build folder keeps this apart from your normal build. The pointer does not move, and the presets keep using `external/Kinetra`. So before you push Lab, bring `external/Kinetra` to the pushed engine commit and check the normal build.

If you used the option in `build/` itself, set it back with `-DKINETRA_SOURCE_DIR="$PWD/external/Kinetra"`; CMake remembers it otherwise.

## Changes across both repositories

Say a lab needs something that the engine should offer. That makes two pull requests, one in each repository, and the order matters:

1. Commit the change in Kinetra, on a branch of its own, push it and open its pull request.
2. Commit the pointer to that branch in Lab, together with what the lab does with it, and open a pull request that links the first.
3. Merge Kinetra first, with a merge commit, then Lab.

[Changing the engine from Lab](Shared-external-git) has these steps as commands. The rules behind them are in [Git with the engine submodule](Work-agent-guide#git-with-the-engine-submodule) and in Kinetra's [changes across Kinetra and Lab](https://github.com/SMB-M87/Kinetra/wiki/Work-workflow#changes-across-kinetra-and-lab).

Changes never flow the other way. Something from a lab that other programs could use is written again in Kinetra and published there.
