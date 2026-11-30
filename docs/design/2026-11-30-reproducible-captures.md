# Reproducible captures: every due tick in the capture tool

Status: implemented · Branch: `ccr-7f42a56e-7o0yt5`, started on [#212](https://github.com/SMB-M87/Kinetra-Lab/pull/212)'s branch, which merged before this pull request opened · Related: roadmap: *A reproducible Demo debug capture*, closed here, [motion aids, open points](2026-11-30-debug-arrows-and-motion-aids.md#open-points), [capture tool](../../tools/capture/README.md)

`demo-debug` came out different on two runs of the same build on one machine. The cause is the tick budget of every Lab session: a frame runs at most the ticks that fit in a share of its interval at the wall-clock cost earlier ticks took, so how many ticks a captured frame runs depends on how busy the machine is. This change lets the capture tool switch the budget off for the sessions it starts, so every capture runs exactly the ticks its script's time owes, and refreshes the captures that this changes.

## Table of contents

- [Problem](#problem)
- [Goals and non-goals](#goals-and-non-goals)
- [Decisions](#decisions)
- [Design](#design)
- [Affected areas](#affected-areas)
- [Test plan](#test-plan)
- [Review](#review)
- [Verification](#verification)
- [Pull request](#pull-request)
- [Open points](#open-points)

[Directory guide](README.md) · [Project overview](../../README.md) · [Documentation index](../README.md)

## Problem

Every Lab session limits the ticks of a frame with a `kinetra::TickBudget`: `budget_.ticks(kinetra_lab::tick_share * interval)` divides 75% of the frame's interval by the average wall-clock cost of the earlier ticks, which `kinetra::timed_ticks` measures with `std::chrono::steady_clock` (`labs/demo/src/presentation/session.cpp:80`, `labs/dotio/src/presentation/session.cpp:78`, `labs/i4sim/src/presentation/session.cpp:85`; `external/Kinetra/include/kinetra/view/timing.h:143`). The clock drops whatever the limit cuts off (`kinetra::TickClock::advance`). The capture tool advances a session by a scripted 1/60 s per step (`tools/capture/src/stage.cpp:110`) with the session's own budget, so a captured frame runs as many ticks as this machine managed at that moment.

Measured on this branch's base, with a temporary print of `demo::Application::ticks_run()` after each step of `demo-debug` (Demo at 120 UPS owes 2 ticks a step):

- A single run on an idle machine: steps 1 to 5 ran 1 tick each. The first ticks of Terrain are dear, the budget's cost rises at once and comes down by a quarter per frame, so the start of every Demo capture drops ticks.
- Ten runs at once on four cores: each run dropped a tick in 6 to 15 steps, at other steps in each (for example steps 1–10 and 108 in one, 1–9, 34, 56, 65 and 66 in another). The ten PNGs came out in 7 different versions.

The committed `demo-debug.png` matched none of them.

## Goals and non-goals

Goals:

- A capture of Demo, Dotio or i4sim runs the ticks its script's time owes at the session's UPS, whatever the ticks cost on the machine, in the screenshots and clips (`Stage`) and in the tour and the shared-UI clips (`Tour`).
- Two runs of the capture tool give the same files, also on a busy machine.
- The committed captures that this changes are refreshed.

Non-goals:

- A person's session keeps its budget: on a slow machine the simulation slows down, not the window.
- The graphics tests keep the budget; they check behavior, not pixels.
- *Reproducible Dotio captures* stays an item of its own: its scripts react to the world, and its tour chapter is checked separately.
- No engine change: `TickBudget` and `timed_ticks` stay as they are.

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Where the switch lives | `kinetra_lab::Session::run_every_due_tick()`, with a protected `frame_tick_limit()` that the three sessions call in place of their own `budget_.ticks(tick_share * interval)` | The share and the use of the budget are Lab policy (`kinetra_lab/debug.h`); one switch serves all three labs, and the three copies of the formula become one. Alternatives: a clock the engine's `timed_ticks` would take (an engine change for a tool's need, and a zero cost would leave the budget's first guess of 64 as a cap); a launcher option passed to every `create_session` (more plumbing for the same effect) |
| The limit while it is on | None: every tick the clock owes runs | It is what a machine that is fast enough runs, which is what a capture should show. The script chooses the elapsed time and the UPS, so no frame can owe an unbounded number of ticks; the clock still runs only what is due |
| Which sessions | Every session the capture tool starts: `Stage::start`, `start_dotio`, `start_i4sim`, and the sessions `Tour` starts through the launcher's menu | The same budget decides every lab's ticks; Dotio's and i4sim's captures came out the same so far only because their ticks are cheap enough |
| Media | Render every capture again with the new tool and commit each that changed; the shared-UI GIFs in Kinetra stay | A change to `Stage` makes all captures stale ([media guide](../media/README.md#which-captures-a-change-makes-stale)). Kinetra's table says a Lab change that alters only Demo in those GIFs waits for the next Kinetra change that makes them stale |

## Design

```mermaid
flowchart LR
    Stage["Stage::start / start_dotio / start_i4sim"] --> Switch["capture::run_every_due_tick(session)"]
    Tour["Tour::step: SessionHost::start"] --> Switch
    Switch --> Base["kinetra_lab::Session::run_every_due_tick()"]
    Base --> Limit["frame_tick_limit(budget, interval)"]
    Limit -->|"off (default)"| Budget["TickBudget::ticks(tick_share × interval)"]
    Limit -->|on| Max["no limit"]
```

- `kinetra_lab::Session` gets `run_every_due_tick()`, `runs_every_due_tick()` and the protected `frame_tick_limit(const TickBudget &, double interval)`. Demo, Dotio and i4sim call `frame_tick_limit` where they called `budget_.ticks(tick_share * interval)`; their budgets go on measuring, so nothing else changes in a person's session.
- `capture::run_every_due_tick(kinetra::Session *)` (`stage.h`) sets the switch on a Lab session and leaves any other session, or none, alone. `Stage` calls it after each of its three starts; `Tour::step` calls it right after `SessionHost::start`, before the session's first `advance()`.

## Affected areas

- `labs/shared/include/kinetra_lab/session.h`: the switch and `frame_tick_limit`.
- `labs/demo/src/presentation/session.cpp`, `labs/dotio/src/presentation/session.cpp`, `labs/i4sim/src/presentation/session.cpp`: the limit through `frame_tick_limit`.
- `tools/capture/include/capture/stage.h`, `tools/capture/src/stage.cpp`, `tools/capture/src/tour/tour.cpp`: the switch on every session the tool starts.
- `tools/capture/tests/capture_tests.cpp`: the new case.
- `docs/media/`, `launcher/previews/`: the refreshed captures and stills.
- `tools/capture/README.md`, `docs/media/README.md`, `docs/roadmap.md`.

## Test plan

| Goal | Scenario | Check |
| --- | --- | --- |
| A captured session runs the ticks its time owes | Demo and Dotio sessions advanced by one 2 s frame: with the budget they run its first guess (64); after `capture::run_every_due_tick` all 240 or 120 due ticks, frame after frame; i4sim's session takes the switch; no session (the menu) is accepted | New case in `kinetra_capture_tests`; fails when `frame_tick_limit` ignores the switch or the capture helper does not set it |
| A person's session keeps the budget | The same Demo and Dotio sessions without the switch run 64 ticks | The same case |
| Two runs give the same files under load | Every scene, two runs of the old and two of the new tool at once beside four busy loops on four cores | Compare all files of each pair |
| Existing behavior | The sessions' suites, the capture smoke test and the Lab suites | Targeted and Full levels below |

## Review

By the author, against the diff of the branch and the review lessons:

| Finding | Resolution |
| --- | --- |
| The first draft of the test said a session of another application is left alone, while its stand-in is a Lab session and takes the switch | The check removed; the case checks that the menu (no session) is accepted, and the helper's cast is the only branch left |
| The test's comment gave Dotio a real-time UPS of 120; it is 60 | Corrected; 2 s at 60 still owe 120 ticks, above the budget's first guess |
| Would a frame without a limit run away? | No: the scripts set at most four times a lab's real-time UPS (the tour's UPS rows), and the clock owes only what the scripted 1/60 s is worth; a full refresh took 2 min 15 s, as before |
| Does the switch reach the sessions the tour starts through the launcher's menu? | `Tour::step` sets it right after `SessionHost::start`, before the first `advance()`; the shared-UI clips came out the same in two runs under load, and the tour's first eight seconds run in the smoke test |
| `demo-clip.gif` came out different from the committed GIF | Its frames match the old tool's, so it is the known edge noise of another Mesa or ffmpeg ([motion aids, open points](2026-11-30-debug-arrows-and-motion-aids.md#open-points)); not committed, as the media guide says |
| Docs that described the budget or Dotio's reproducibility | Updated: the capture tool's README and `capture_tour.sh`, the media guide, *Launcher and overlays*, the shared Lab code in `labs/README.md`, Demo's and Dotio's READMEs, and the roadmap item *Reproducible Dotio captures*, which keeps only the tour's chapter and its scripts |

## Verification

| Check | Result |
| --- | --- |
| The cause, with a temporary print of `ticks_run()` after each step of `demo-debug` (not committed) | One run on an idle machine: steps 1–5 ran 1 tick of 2. Ten runs at once on four cores: 6 to 15 steps with 1 tick each, at other steps per run; 7 different PNGs of ten |
| New case, failing first: `frame_tick_limit` returning the budget whatever the switch | Fails: Demo 64 and then 7 ticks instead of 240, Dotio 64 instead of 120 |
| New case, failing first: `capture::run_every_due_tick` setting nothing | Fails: the switch is off, Demo 64 and then 6 ticks, Dotio 64 |
| `cmake --build --preset dev --target kinetra_lab_tests kinetra_capture_tests kinetra_capture`, `ctest --preset dev -R '(^kinetra_lab:)\|(^kinetra_capture)'` | 45 of 45 passed |
| `cmake --build --preset graphics --target kinetra_demo_presentation_tests kinetra_demo kinetra_dotio_presentation_tests kinetra_dotio kinetra_i4sim_presentation_tests kinetra_i4sim kinetra_capture`, `ctest --preset graphics -L graphics -R '(kinetra_demo_graphics\|kinetra_smoke:demo)\|(kinetra_dotio_graphics\|kinetra_smoke:dotio)\|(kinetra_i4sim_graphics\|kinetra_smoke:i4sim)\|(kinetra_capture_smoke)'` | Built without warnings; 42 of 42 passed |
| Every scene, two runs of the old tool and two of the new at once, beside four busy loops on four cores (3 min 42 s), every file of each pair compared | Old tool: 10 of 39 scenes differ (`demo-debug`, `demo-aids`, `demo-debug-clip`, `i4sim-clip`, `i4sim-debug-clip`, four `i4sim-showcase-*-clip`s and Kinetra's shared-UI clips). New tool: all 39 the same |
| `tools/capture/capture_media.sh build-graphics`, every scene | Changed: `demo-debug.png`, which the old tool rendered with ticks dropped at the start, looked at and committed; `demo-clip.gif`, edge noise only (Review), not committed. Byte for byte as committed: every other capture, the launcher's stills and Kinetra's five shared-UI GIFs |
| `python3 external/Kinetra/tools/check_docs.py` | All links resolve |
| `python3 external/Kinetra/tools/check_copies.py --base origin/ccr-e4bba5fe-5cvlfa` (#212's head, the tree `main` has since its merge) with `--term` for *differs per run*, *not checked yet*, *tick budget* and `tick_share`, and `git grep --recurse-submodules -n -i` for *differs per run* and *differs from run to run* | Every hit read; the stale sentence in the media guide's tour section was corrected, the rest describe the budget as it still is for a person's session |
| CI on the pull request | See the pull request's checks |

## Pull request

Title: `fix(capture): run every due tick, so captures are the same on every run`

Summary: every Lab session limits a frame's ticks by the wall-clock cost of earlier ticks (`kinetra::TickBudget`), so a captured frame ran as many ticks as the machine managed at that moment, and captures of Demo and i4sim differed between runs. A Lab session can now run every due tick (`kinetra_lab::Session::run_every_due_tick()`), and the capture tool switches that on for every session it starts. Closes the roadmap item *A reproducible Demo debug capture*.

Changes:

- `kinetra_lab::Session`: `run_every_due_tick()`, `runs_every_due_tick()` and the protected `frame_tick_limit()`, which Demo, Dotio and i4sim call in place of their own `budget_.ticks(tick_share * interval)`.
- Capture tool: `capture::run_every_due_tick()` after each start in `Stage` and after `SessionHost::start` in `Tour`; a new case in `kinetra_capture_tests`.
- `docs/media/demo-debug.png` refreshed; every other capture came out byte for byte as committed.
- Docs: capture tool README and `capture_tour.sh`, media guide, launcher and overlays, `labs/README.md`, Demo's and Dotio's READMEs, roadmap.

Design: `docs/design/2026-11-30-reproducible-captures.md`.

Verification: as in the design document: the failing-first runs of the new case, the targeted dev and graphics suites, and every scene rendered twice at once under load (old tool 10 of 39 scenes differ, new tool none).

Review notes: a person's session keeps its budget; only the capture tool sets the switch. The tour's Dotio chapter is not checked (roadmap *Reproducible Dotio captures*).

Dependencies and merge order: none left; it started on [#212](https://github.com/SMB-M87/Kinetra-Lab/pull/212)'s branch, which has merged. No Kinetra change; the pointer is the one on `main`.

Follow-up: *Reproducible Dotio captures* keeps the tour's chapter and its scripts.

## Open points

- The graphics tests keep the budget. None of them depends on a tick count measured in a frame so far; a future test that does would set the switch too.
- `demo-clip.gif` stays with its known edge noise until a change to Demo's normal view refreshes it ([motion aids, open points](2026-11-30-debug-arrows-and-motion-aids.md#open-points)).
- Whether the tour's Dotio chapter is the same on every run is not checked ([roadmap](../roadmap.md#later), *Reproducible Dotio captures*). Since measured: it is ([Reproducible Dotio captures](2026-11-30-reproducible-dotio-captures.md#verification)).
