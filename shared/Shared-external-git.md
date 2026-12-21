# Changing the engine from Lab

You found something in the engine while working on a lab, and want to change both. This page is the recipe, command by command: a branch in the engine, a commit there, and a commit in Lab that points to it. It also shows how to bring the engine folder to Kinetra's newest state by hand.

## Table of contents

- [Before you start](#before-you-start)
- [Change Kinetra from inside Lab](#change-kinetra-from-inside-lab)
- [After the merge](#after-the-merge)
- [Change Kinetra in a standalone checkout](#change-kinetra-in-a-standalone-checkout)
- [Put the submodule on Kinetra main](#put-the-submodule-on-kinetra-main)

[Using the engine](Shared-external) · [Documentation index](Home)

## Before you start

Run `git status` in Lab *and* in `external/Kinetra` before you switch a branch or update the submodule, and save what you find. Add files by name, never all at once: a moved engine folder counts as a change of Lab and is easily committed by accident.

The engine is fetched over HTTPS. If you push with an SSH key, let Git use it for pushing only. You do this once per machine:

```sh
git config --global url."git@github.com:".pushInsteadOf "https://github.com/"
```

## Change Kinetra from inside Lab

The engine folder normally stands on no branch, so make one before you edit:

```sh
git -C external/Kinetra switch -c <type>/<topic>
```

Change the engine there and the lab in Lab. Build and test what you touched, in both, against the same source. For Lab that is the command from [verification in Lab](Work-agent-guide#verification-in-lab), for Kinetra its [choice of tests](https://github.com/SMB-M87/Kinetra/wiki/Tools-testing#choosing-targeted-tests). The full set runs in CI.

```sh
cmake --build --preset dev --target <targets>
ctest --preset dev -R '<regex>'
```

Commit the engine, push it and open its pull request:

```sh
git -C external/Kinetra status
git -C external/Kinetra add <engine files>
git -C external/Kinetra commit -m "<type>(<scope>): <summary>"
git -C external/Kinetra push -u origin <type>/<topic>
```

Then commit the pointer in Lab, with the change of the lab, and open a pull request that links the first:

```sh
git diff --submodule=log external/Kinetra
git add external/Kinetra
git commit -m "<type>(<scope>): <summary>"
git push -u origin <type>/<topic>
```

As long as the engine's pull request is in review and its branch moves, the Lab branch follows with a new pointer commit.

## After the merge

Kinetra merges first. The Lab pull request then merges with the pointer it was tested with, the commit on the engine's branch. **Do not first move the pointer to Kinetra's `main` on that pull request**: its whole CI would run again for nothing.

Right after, a workflow in Kinetra (`lab-pointer`) opens a small pull request that moves Lab to the engine's `main`, and GitHub merges it when CI passes. Until then a submodule on `main` shows as changed. Only when that workflow has failed do you do it [by hand](#put-the-submodule-on-kinetra-main).

The commit on the branch stays reachable because Kinetra merges with a merge commit. A squash is not allowed, since it would make that commit disappear. If it happened anyway, the Lab pull request must point to the squashed commit before it merges, and its CI runs again.

## Change Kinetra in a standalone checkout

You may also work on the engine in its own folder and push from there. Then select that commit in Lab's submodule, and go on with the pointer commit above:

```sh
git -C external/Kinetra fetch origin
git -C external/Kinetra switch --detach origin/<type>/<topic>
cmake --workflow --preset ci
git diff --submodule=log external/Kinetra
```

Fetching alone does not change the files, and pushing the engine alone changes nothing in Lab.

## Put the submodule on Kinetra main

Check first that nothing of your own is in there:

```sh
git -C external/Kinetra status
git -C external/Kinetra switch main
git -C external/Kinetra pull --ff-only
git submodule status
```

If the pull asks for an SSH key, your clone still has an old address; run `git submodule sync --recursive` once. In lazygit you do the same from the *Submodules* tab of the Files panel: Enter on `external/Kinetra`, space on `main`, `p` to pull and Esc to go back.

Lab now probably shows `modified: external/Kinetra (new commits)`, and the status a `+`. That is also the case when the recorded commit is already part of `main`, because the tip of `main` is the merge commit after it. You have two choices.

**You only wanted to look.** `git submodule update external/Kinetra` brings back the recorded engine. As long as you commit nothing, nobody else notices.

**Lab should use this engine.** Make sure that `git -C external/Kinetra status -sb` shows `## main...origin/main` without `[ahead N]`, so that the commit is published. Then no pull request in Kinetra is needed:

```sh
git switch -c build/<topic>
git diff --submodule=log external/Kinetra
git add external/Kinetra
git commit -m "build: update Kinetra to its main"
git push -u origin build/<topic>
```

Open the pull request with `gh pr create`. It is a *pointer-only* pull request and merges once CI passes. When Kinetra changed only things that Lab's build does not read (Markdown, `docs/`, `.agents/`, `.claude/`, `.github/`, `tools/`), CI runs just the documentation check. This shows what changed:

```sh
git -C external/Kinetra diff --name-only <old> <new>
```

A pointer to a commit on a *branch* of Kinetra is never pointer-only. CI warns *Pointer not on Kinetra main* and runs in full, and that pull request merges after its Kinetra one.
