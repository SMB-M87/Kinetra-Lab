# Agents

The rule kernel for Kinetra-Lab: what binds a session here beyond [Kinetra's kernel](external/Kinetra/AGENTS.md), which applies in full, with its word list and its routing table under `external/Kinetra/`. Read both at the start, nothing else; open another page when a table names it for your task. [Lab's agent guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide) holds each rule's detail and reason. Explicit user instructions take precedence. The skills are Kinetra's, in [external/Kinetra/.agents/skills](https://github.com/SMB-M87/Kinetra/wiki/Skills). If `external/Kinetra` is empty, run `git submodule update --init --recursive`.

## Rules

- **Lab owns the applications** (Demo, Dotio, Evo, i4sim, Reversi, Skatepark), the bundled launcher `kinetra`, the tools in `tools/`, and their tests and media. A mechanism without a game rule moves to Kinetra, even with one user; what is no engine topic and is shared by applications lives in `labs/shared` ([scope](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#scope)).
- **No mathematics in Lab:** an application calls Kinetra's; a function Kinetra lacks is added there first. `tools/math_check/check_math.py` keeps it, and its allowlist only shrinks.
- **Layers** ([boundaries](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#lab-boundaries)): logic is headless and links only `Kinetra::Simulation` and `kinetra_lab/input.h` and `debug.h`; saved data goes through `kinetra_lab_storage`, never from logic; applications never include each other's headers, Evo's school excepted.
- **Verify** ([detail](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#verification-in-lab)): `python3 tools/verify/verify_impact.py` names the level and the commands for the branch, `--run` runs them; a path no row covers is Full; a new suite, executable or area adds its row to [the table](tools/verify/impact.md) in the same commit. A change to `labs/*/src` or `labs/*/include` also runs `python3 tools/math_check/check_math.py --base origin/main`; `verify_impact.py` also runs Kinetra's `check_comments.py --root . --base origin/main`; C++ runs `tools/tidy/tidy_changed.py` before the push. Run CI's presets locally only to reproduce a failure.
- **Warning-free:** every Lab target builds with the shared warnings as errors; fix the cause.
- **Git with the submodule** ([detail](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#git-with-the-engine-submodule)): pull a local branch with `--ff-only` in Lab and in `external/Kinetra` first; Lab `main` records a commit on Kinetra `main`, so a pull request that records a Kinetra branch commit merges after its Kinetra pull request.
- **Docs** ([detail](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#documentation-in-lab)): no code comments (Kinetra's `check_comments.py`, in CI's gate); Lab's explaining pages, a module's page among them, live on Lab's `wiki` branch and reach the wiki through a pull request against it; after a merge Kinetra's writer updates them there, one writer for a change across both repositories; refresh screenshots and clips only when the user asks, and look at each one before committing it.
- **Evo** ([its rules](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#evos-own-rules)): for `labs/evo` some rules are relaxed; the user's feedback comes at a version, so decide, record the decision and put questions into the version's text.

## Read for your task

Start from Lab's agent map, `docs/agent-map.md`, for Lab's files, and from `external/Kinetra/docs/agent-map.md` for the engine; else run `tools/agent_maps.sh`. Kinetra's table applies; for Lab's own pages, on the wiki (read them from `git worktree add ../Kinetra-Lab-wiki origin/wiki`):

| Task | Read |
| --- | --- |
| A Lab rule's detail or reason | Its section of [Lab's agent guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide) |
| What Lab owns, a mechanism for Kinetra | [Scope](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#scope) |
| Targets, layers, includes | [Lab boundaries](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#lab-boundaries), [system architecture](https://github.com/SMB-M87/Kinetra-Lab/wiki/Shared-architecture) |
| Pick or run the checks | `python3 tools/verify/verify_impact.py` ([tool](https://github.com/SMB-M87/Kinetra-Lab/wiki/Tools-verify)); presets, CI and test selection in [Verification in Lab](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#verification-in-lab) |
| The pointer, a change in both repositories | [Git with the engine submodule](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#git-with-the-engine-submodule), [external dependencies](https://github.com/SMB-M87/Kinetra-Lab/wiki/Shared-external) |
| READMEs, the wiki, media | [Documentation in Lab](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#documentation-in-lab) |
| Work on Evo | [Evo's own rules](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#evos-own-rules) |
| Where an application or tool lives | [Functionality index](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#functionality-index), then its README |
| Releases, videos, the sprint log | [Lab's way of working](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work#what-is-labs-own) |
