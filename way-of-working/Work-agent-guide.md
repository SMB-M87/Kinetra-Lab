# Agent guide for Kinetra-Lab

This page holds the detail and the reasons behind the short list of rules that every session in Lab reads. Open the section a rule sends you to.

The list is [AGENTS.md](https://github.com/SMB-M87/Kinetra-Lab/blob/main/AGENTS.md). [Kinetra's agent guide](https://github.com/SMB-M87/Kinetra/wiki/Work-agent-guide) applies in full; here stands only what Lab adds. The user's explicit word goes before both.

## Table of contents

- [Scope](#scope)
- [Lab boundaries](#lab-boundaries)
- [Verification in Lab](#verification-in-lab)
- [Git with the engine submodule](#git-with-the-engine-submodule)
- [Documentation in Lab](#documentation-in-lab)
- [Evo's own rules](#evos-own-rules)
- [Functionality index](#functionality-index)

[Project overview](Project-overview) · [Documentation index](Home)

Subpages: [Verification in detail](Work-agent-guide-verification)

## Scope

Lab owns the applications (Demo, Dotio, Evo, i4sim, Reversi, Skatepark), the launcher `kinetra`, `tools/`, and their tests and media. The engine is Kinetra's.

Where does something new belong? The first line that fits:

1. **A mechanism without a game rule** goes to Kinetra, with a design document, even with one user ([boundary rule](https://github.com/SMB-M87/Kinetra/wiki/Work-agent-guide#architecture-boundaries)).
2. **No engine topic, but shared:** `labs/shared`.
3. **A rule of one application:** that application.

**No mathematics in Lab.** Geometry, interpolation, random draws and raster functions exist once, in Kinetra; one it lacks is added there first. `python3 tools/math_check/check_math.py` ([mathematics check](Tools-math_check)) fails CI on a new case in `labs/*/src` or `labs/*/include`. Its allowlist only shrinks. A case that has to stay is an `exception` line with its reason, which the review judges. [Evo](#evos-own-rules) may start a mechanism or its mathematics in its own folder.

## Lab boundaries

A layer may only use what is listed for it ([Kinetra's layer rule](https://github.com/SMB-M87/Kinetra/wiki/Work-conventions-layout#layers-and-dependencies)). [Build targets](Shared-architecture-targets) shows every library.

- **Logic**, `kinetra_<lab>_logic`: headless rules and state, window-free input mapping and debug-menu rows. May use `Kinetra::Simulation`, and from the shared headers only `kinetra_lab/input.h` and `kinetra_lab/debug.h`.
- **Beside the logic**, headless, for an engine module that logic may not link: `kinetra_dotio_replay`, which uses its own logic and `Kinetra::Control`. Never storage or the runtime.
- **Presentation**, `kinetra_<lab>_presentation`: session, panels, drawing. May use its own logic and what lies beside it, `Kinetra::Runtime`, the shared helpers, `kinetra_lab_storage`, and `Kinetra::Launcher` for its menu widgets.
- **Programs**, the composition roots: `kinetra`, `kinetra_<lab>`, `kinetra_sessions`, `kinetra_capture`, `kinetra_bench`. May use the presentations and `Kinetra::Launcher`. The labs' programs and `kinetra_capture` also use `kinetra_sessions`. `kinetra_evo`, `kinetra_sessions` and `kinetra_capture` also use `kinetra_evo_school`. `kinetra_bench` uses only the labs' experiment adapters and `Kinetra::Experiment`.

- **Logic opens, writes and changes no file.** It returns text, or writes to an interface its caller fills. Saved data goes through `kinetra_lab_storage`; a rule *about* saved data, such as when Dotio has a new record, stays in logic without JSON. `python3 tools/logic_io/check_logic_io.py` fails CI on new file access, and its allowlist only shrinks ([tool](Tools-logic_io)).
- **Only a program a person starts makes the store of the data folder.** Captures, the bench, smoke runs and tests keep one in memory, so a person's data never changes them ([saved data](Shared-saved-data#the-runs-store)).
- **Applications never include each other's headers.** Only Evo's school reads the other labs' logic, through their public headers, privately and unchanged.
- **A presentation never depends on the launcher** in `launcher/`.
- **One `include/<name>/` per module**, and a `src/` that mirrors it. Include as `"i4sim/simulation/simulation.h"`, never `../`.
- **Logic builds and tests without the runtime**, with `-DKINETRA_LAB_BUILD_RUNTIME=OFF`.
- **i4sim's blueprints are a data format.** Changing their fields is a contract change. i4sim needs nlohmann JSON 3.11 or newer.

## Verification in Lab

One command picks the checks for your change:

```sh
python3 tools/verify/verify_impact.py
python3 tools/verify/verify_impact.py --run
```

It reads your branch's changed paths and prints the level (Docs, Targeted or Full) with the commands; `--run` runs them. A path that no row of [its table](Tools-verify-impact) covers is Full; add a row in the commit that adds a suite, an executable or an area.

**Keep it fast.** Verify locally only the suites the change touches and leave the rest to CI: no full suites and no series of experiments per pull request. Experiment or measure only where a decision needs the answer, and report it in a line or short table.

**At Full, CI's gate is part of the check**, on Ubuntu and on Windows (GCC and Clang). Run `ci`, `headless`, `graphics`, `asan`, `fuzz`, `coverage` or `windows` locally only to reproduce a CI failure. On a [step of a merge train](Work-ci-gate#a-step-of-a-merge-train) CI builds nothing before the merge: your local run is the evidence, so write it in *Verification*.

Some changes ask for one more command:

- `labs/*/src` or `labs/*/include`: `python3 tools/math_check/check_math.py --base origin/main`, at every level;
- C++, before pushing: `python3 tools/tidy/tidy_changed.py --base origin/main` after `cmake --preset tidy`;
- a blueprint loader: `cmake --workflow --preset fuzz`;
- `video.yml`: run it on the branch and read the run, since it runs only by hand or on a tag.

A warning is an error in every target. Fix the cause.

More: [verification in detail](Work-agent-guide-verification) and [continuous integration](Work-ci).

## Git with the engine submodule

Kinetra's [rules across Kinetra and Lab](https://github.com/SMB-M87/Kinetra/wiki/Work-agent-guide#git) apply. The commands are in [using the engine](Shared-external).

Before work on a local branch, pull it with `git pull --ff-only`, in Lab *and* in `external/Kinetra`. A local branch can lag behind.

Lab `main` records a commit on Kinetra `main`. A pull request that records a commit of a Kinetra *branch* merges after its Kinetra one. It is not pointer-only: CI warns *Pointer not on Kinetra main* and runs in full.

For a pointer-only pull request, CI runs only the documentation check when nothing that is built changed in Kinetra between the two pointers, and else in full.

## Documentation in Lab

**Where a page lives.** Explaining pages live on the `wiki` branch, one file per page under its wiki name. They change through a pull request against `wiki`, never on `main` or in the wiki itself. To read them:

```sh
git fetch origin wiki && git worktree add ../Kinetra-Lab-wiki origin/wiki
```

`main` keeps what a build, a test or a tool reads: `AGENTS.md`, `README.md`, `SECURITY.md`, `CONTRIBUTING.md`, `docs/media/`, `docs/releases/<version>.md`, the cards `labs/<lab>/docs/cards.md`, `labs/i4sim/blueprints/README.md`, `labs/evo/docs/ui-study.md` and the impact table. A page on `main` links a wiki page by its full address. The branch's `.docs-baseline` lists known diagram and table failures and may only shrink.

**No code comments** ([why](https://github.com/SMB-M87/Kinetra/wiki/Work-documentation#code-comments)). CI runs `check_comments.py`, which alone holds the exceptions.

**Decisions** and the plan go in the pull request. One that sets a rule for later changes also goes into the architecture, a module page or a contract page. Planned work is an issue. Everything for agents lives in `.agents/`, the skills in Kinetra's.

**The writer** ([skill](https://github.com/SMB-M87/Kinetra/wiki/Skill-writer)) updates the pages after a merge, so a worker does not. Its pull request, against `wiki`, waits for `docs-check` and merges with Kinetra's `tools/merge_pr.py`. It leaves alone what stays on `main` and names it as a follow-up. When nothing needs explaining it says so in one line on the code pull request. A change across both repositories gets one writer, started by whoever merged last, with both pull requests. A pointer-only pull request is no change of its own; there the writer reads the range of Kinetra it records.

**Media.** Refresh screenshots and clips only when the user asks or for a version, and look at every file before you commit it. `tools/capture/capture_media.sh` makes them ([capture tool](Tools-capture)). The version's video is not in the repository.

## Evo's own rules

Evo is the agent's playground, and the user allowed it to deviate, to reach more in one step. For `labs/evo`, and for the school's reading of the other labs, these replace the rules they name; everything else holds.

| Rule elsewhere | In Evo | Why |
| --- | --- | --- |
| A stack of small pull requests | One per playable step, which may hold several mechanisms; a stack only where review needs it | The user judges what a viewer can see |
| A plan before the code for a design choice | The decision goes into [Evo's decisions](Evo-decisions) and the pull request. A plan stays for a change outside `labs/evo` | Nobody waits on the plan |
| A mechanism moves to Kinetra; no mathematics in Lab | Both may start in `labs/evo` until they settle or a second user appears; then they move. Each is an `exception` line in the [allowlist](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/math_check/allowlist.txt) that names this rule | It changes daily; an engine should not |
| Claims across seeds in each pull request | Check on two or three seeds. The eight-seed measurements run in one batch before the version, and only then go into the [findings](Evo-findings) | One batch costs less |
| Clean code everywhere | An experiment behind a flag may be rough; clean it up in the pull request that makes it the default | A failed one is thrown away |

**Unchanged**, so that the next session can take over: determinism and the recorded fingerprint on all three compilers; a headless test for every rule; no warnings, and clang-tidy; the CI gate before a merge; the contracts of Evo's public headers on its page; a description and a page that a newcomer can follow; and no change to the other labs.

**Feedback comes at a version.** The user reacts in the version's discussion. In between the agent cannot ask: it decides, records the decision in the issue or pull request, never assigns the user an issue for a choice, and puts its questions into the version's text.

## Functionality index

- **An application** is in `labs/<lab>/`, its tests in `tests/` there, its page is [Demo](Demo), [Dotio](Dotio), [i4sim](I4sim), [Evo](Evo), [Reversi](Reversi) or [Skatepark](Skatepark).
- **The launcher** is in `launcher/` ([launcher code](Launcher-code)), and **what the labs share** in `labs/shared/` ([shared code](Shared-code)).
- **A tool** is in `tools/<name>/` with its own `tests/`; its page is `Tools-<name>` ([all tools](Tools)).
- **A version** is in `docs/releases/` and `tools/capture/releases/` ([making a version](Releases-making)), and **a workflow** in `.github/workflows/` ([continuous integration](Work-ci)).

For a single name, search `docs/agent-map.md`, here or in `external/Kinetra`.
