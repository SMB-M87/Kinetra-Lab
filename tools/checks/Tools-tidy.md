# clang-tidy on changed files

clang-tidy reads C++ and points out likely mistakes: a copy that was not needed, a variable that is used after it was moved away, a name that breaks our conventions. Checking the whole project takes minutes, so this script checks only the files you changed. Lab's code has no findings today, so whatever it reports comes from your change.

## Table of contents

- [Use](#use)
- [When it finds something](#when-it-finds-something)
- [What it checks](#what-it-checks)
- [The checks](#the-checks)
- [Code scanning](#code-scanning)
- [Changing this tool](#changing-this-tool)
- [Tests](#tests)

[Tools](Tools) · [Verification in Lab](Work-agent-guide#verification-in-lab) · [Documentation index](Home)

## Use

```sh
cmake --preset tidy
python3 tools/tidy/tidy_changed.py --base origin/main
```

The first command only prepares; nothing is compiled. The second checks every C++ file that differs from the point where your branch left `main`, including files you have not committed yet. A file takes about half a minute, most of it spent on reading the headers it includes.

| Option | Effect |
| --- | --- |
| `--base REF` | Check what changed since the branch left `REF` |
| `--all` | Check every file of Lab, about six minutes on four processors |
| `--list` | Only name the files |
| `--jobs N` | Files at the same time; by default one per processor |
| `--build DIR` | Another build folder than `build-tidy` |
| `--clang-tidy PROGRAM` | Another clang-tidy |
| `--sarif FILE` | Also write the findings in a form that GitHub can show |

You need Python 3, Git and clang-tidy 18 or later, which Ubuntu 24.04 has. The exit code is 0 when all is clean, 1 when something was found, and 2 when the command or the preparation was wrong.

## When it finds something

Each finding has a message and, in brackets, the name of the check. Fix the cause.

Sometimes the check is wrong about one line. Then add `// NOLINT(<check>): <reason>` to that line. If a check is wrong about our code in general, remove it from the configuration, with the reason and in a commit of its own.

CI runs the same command on every pull request, and a finding fails it. So a reviewer never has to look for these.

## What it checks

The `.h` and `.cpp` files under `labs/`, `launcher/` and `tools/`. Kinetra has its own checks.

A header cannot be read by itself: what it means depends on the file that includes it. So the script checks a changed header through a source file that uses it, if possible one of the same module. Only a header that nobody includes is checked alone. Findings in Lab's headers count wherever they turn up; those in Kinetra's or the system's do not.

Two headers do not exist until something is built. The script makes those first.

## The checks

[.clang-tidy](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.clang-tidy) has a chosen set: everything about likely mistakes (`bugprone-*`) and about waste (`performance-*`), a few about modern style and readability, and the [naming rules](https://github.com/SMB-M87/Kinetra/wiki/Work-conventions#naming). For each check that is left out, a comment in the file says why. Either it contradicts a convention or it was wrong every time.

## Code scanning

With `--sarif` the findings also go to GitHub. They appear beside the line in the pull request and in the tab **Security and quality**. There each has a history and can be dismissed with a reason.

The tab only shows; the failing check is what stops a merge. Each upload replaces the one before it on that branch, so a finding you fixed disappears with your next push. On `main` the list stays empty, because nothing with a finding gets there. A pull request from a copy of the repository in someone else's account may not upload and skips this.

## Changing this tool

| To | Change |
| --- | --- |
| Add or remove a check | `.clang-tidy`, with a reason when you remove one; then run `--all`, which must stay clean |
| Check another folder | `FIRST_PARTY` in `tidy_changed.py`, and `HeaderFilterRegex` in `.clang-tidy` |
| Change the form for GitHub | `findings` and `sarif` in `tidy_changed.py` |

A change to `.clang-tidy` touches no C++ file, so CI would check nothing. That is why you run `--all` yourself.

## Tests

`kinetra_tidy_changed` (Linux) tests which files are chosen, which source stands in for a header, and the form for GitHub. It uses a stand-in for clang-tidy, so it is quick.

```sh
ctest --preset dev -R '^kinetra_tidy_changed$'
```
