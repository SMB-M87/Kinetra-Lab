# Shared Lab duplication: one copy of what the applications repeat

Status: accepted · Branch: `ccr-658c965c-mx4ax5` (Lab, stacked on [#192](https://github.com/SMB-M87/Kinetra-Lab/pull/192)), `refactor/choice-lists-and-session-step` (Kinetra) · Related: [i4sim convergence](2026-11-29-i4sim-convergence.md), roadmap *Split the large classes*

The user asked to apply coroutines and templates across Lab and Kinetra, because the code feels messy and its parts could be separated better. A survey of both repositories on 2026-11-29 found few places for either technique and the real mess elsewhere: eight classes that each do too much, and about 180 lines that the three applications, the launcher and the capture tool repeat. This first phase removes the repeated lines. The large classes follow in later phases, as roadmap items.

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

Three read-only surveys of `labs/`, `launcher/`, `tools/capture/` and `external/Kinetra` on 2026-11-29, at Lab `81221ea` and Kinetra `3165321`. Line numbers are of that state.

**What repeats between the applications.**

| Group | Copies | Where |
| --- | --- | --- |
| Choice list in a debug menu: a `DebugFolds::list()` heading, then one choice row per enum value that sets the value and closes the list | 5 | `labs/demo/src/debug_panel.cpp:69` and `:102`, `labs/dotio/include/dotio/application.h:154`, `labs/i4sim/src/controller.cpp:464` and `:482` |
| RUNNING and SINGLE TICK rows, the layer row with a swatch, and the dispatch over the open section | 3 each | The same three files |
| Steps of a session's frame: rows only while the menu shows, keys withheld while a number is typed, the inspector's area, update and reset, the tick budget around `advance`, `debug_rows_of` | 3 | `labs/*/src/presentation/session.cpp` |
| A route drawn as a polyline of one width | 3 | `labs/demo/src/presentation/renderer.cpp`, `labs/dotio/src/presentation/presentation.cpp`, `labs/i4sim/src/presentation/world_view.cpp` |
| A whole number read from a command-line argument, with a range | 6 | `labs/shared/include/kinetra_lab/inspector_trace.h:15`, `labs/i4sim/tests/sweep_main.cpp:25`, `labs/i4sim/src/main.cpp:14`, `labs/dotio/src/main.cpp:45`, `labs/demo/src/main.cpp:54`, `launcher/src/main.cpp:20` |
| The trace loop of `--inspect` | 3 | The three `main.cpp` files |
| Test helpers: the tally of passing events, and `wall()` and `mover()` | 2 each | `labs/demo/tests/passing_tests.cpp`, `labs/dotio/tests/passing_tests.cpp`, `labs/demo/tests/showcase_tests.cpp` |
| The handling of a session's request (exit, back to the menu, show its configurations) | 2 | `tools/capture/src/tour/tour.cpp:153-163`, with the comment "as in run_launcher", and `external/Kinetra/src/runtime/launcher.cpp:349-360` |

**What does not repeat, although it looks alike.** The grids of Dotio and Kinetra use different conventions; the passing adapters of Demo, Dotio and i4sim build their movers by application policy; the `*_name` switches keep the compiler's missing-case warning; the launcher's registrations erase a type on purpose. These stay as they are.

**Coroutines.** The code base has none. The state machines in the simulations are reactive: every phase tests its cancel conditions each tick, and other code reads the state from outside. An i4sim simulation must stay a deep copy ([simulation.h](../../labs/i4sim/include/i4sim/simulation/simulation.h), "Copies are deep: tests copy a running simulation to branch off a replay"), and a coroutine frame cannot be copied. The one clean fit was the frame arithmetic of the capture tool's scene scripts, at the cost of a hand-written generator type, because `std::generator` is C++23 and the compilers build C++20.

**Templates.** The existing ones take a callable and live in a `.cpp` or a small header (`WeightedGrid`'s `expand`, `shortest_clear_path`, `inspector_argument`). The survey found about four places where a template removes copies: the choice list (the enum type varies), the argument parser (the number type varies), a walk over Dotio's active pool slots, and the route polyline (the mapping to the screen varies). Everything else is a plain shared function.

**The large classes**, by how much they mix: `dotio::Application`, `dotio::World`, i4sim's `MotionStep`, `demo::Scene`, i4sim's `FactoryController`, `Simulation` and `SimulationCore`, the capture tool's `Tour`, and `kinetra::Runtime`. No include crosses a layer; the mixing is inside the classes.

## Goals and non-goals

Goals:

- Each group of the table above exists once, in the place the [conventions](../../external/Kinetra/docs/conventions.md) give it: a reusable mechanism in Kinetra, application policy in `kinetra_lab`, test helpers in `kinetra_lab_testing`.
- No behavior changes: every golden, fingerprint and characterization test passes without a recorded line changing, every error text of the command line stays word for word, and no capture changes.
- The engine changes only by additions. No existing public signature changes.
- The conventions say that simulation state stays a value that can be copied, and that coroutines are therefore not used in it.
- The later phases are roadmap items, so the large classes are not lost.

Non-goals:

- Splitting any of the large classes: later phases.
- Coroutines, anywhere (*Decisions*).
- A base class that fixes the order of a session's frame (*Decisions*).
- One wording for the command-line errors (*Decisions*).
- Dotio's `TrackerData`, which calls members that do not exist (`labs/dotio/include/dotio/ai/tracker.h:84-88`) and compiles only because nothing instantiates it, and the virtual functions of Dotio's entities that no call reaches through a base: both go with the Dotio phase.

## Decisions

Settled with the user on 2026-11-29 in three rounds, after the surveys of *Problem*.

| Decision | Choice | Why |
| --- | --- | --- |
| Main goal | Separate responsibilities first; coroutines and templates only where they remove demonstrated duplication or a state machine | As recommended. Chosen over applying the techniques for their own sake, which the rule on abstraction speaks against, and over two separate changes |
| Coroutines | None | **Differs from the recommendation**, which was the capture tool only. Chosen over the capture tool, Dotio's enemies and i4sim's products. The gain in the capture tool does not outweigh a generator type of about 60 lines and a new concept in the code base; in a simulation a frame cannot be copied |
| First phase | The duplication between the applications | **Differs from the recommendation**, which was Dotio. Chosen over Dotio, i4sim and Demo. The large classes follow as later phases |
| Engine | Phase 1 may change Kinetra where the work asks for it | **Differs from the recommendation**, which was Lab only. Chosen over Lab only and over the engine first |
| Groups in phase 1 | All four: debug menus, session steps, test helpers and the command line | The command line **differs from the recommendation**, which left it out because every `main.cpp` is Full verification and the error texts differ |
| Session request handling | One public step in Kinetra that `run_launcher` and the capture tour both call | As recommended. Chosen over leaving it for the phase that splits `Tour` and over keeping the copy |
| Where the coroutine decision is recorded | This table, and one sentence in Kinetra's conventions | As recommended. Chosen over this document alone, which no later session reads at the start of a task, and over an ADR, which is for decisions that are hard to reverse |
| Shape of the shared session steps | Free functions in `kinetra_lab` that each session calls in its own order | As recommended. Chosen over a `LabSession<Derived>` base, which would force one frame order on three sessions that differ on purpose, and over the tick budget alone |
| Command-line error texts | Kept word for word; the shared function takes the range and the message | As recommended. Chosen over one wording, which changes visible text, the launcher's `seed` test and its README |
| Pull requests | The agent opens both when the work is done locally and reviewed: Kinetra first, then Lab; the user merges | As recommended. Presentation code, every `main.cpp` and the launcher loop are verified only when CI passes |
| Stack | This branch is built on #192 | The user's instruction of 2026-11-29 |

## Design

A draft; the names are proposals until the code exists.

### Kinetra

- **Choice list.** `DebugFolds` gains a member template, `choices<Value>(entries, DebugChoices<Value>)`, that appends the heading of a list and, while the list is open, one choice row per value. `DebugChoices<Value>` is a parameter object with named fields, as the conventions ask beyond four parameters: `label`, `values`, and the functions `name` (a value's text), `current` (the value in effect) and `choose` (applies one), plus the heading's `depth`. The member closes the list after `choose`. It belongs with `DebugFolds` because it reads and writes that class's own state.
- **Session request.** `SessionHost::step(elapsed, input, camera, menu)` advances the running session and serves its request. It returns a `SessionStep`: `running`, `menu` (the session was destroyed, on `configurations` with the menu's page of what ran open) or `exit` (left to the caller, the session still alive). It takes the `LaunchMenu` as a parameter, since the host does not own one. `run_launcher` and `capture::Tour` call it in place of their own copies.
- **Conventions.** One sentence under the determinism rule: simulation state is a value that can be copied, so a simulation holds no coroutine frame.

### Lab

- **`kinetra_lab/debug.h`** (headless): the RUNNING and SINGLE TICK rows from two callables, since their effect differs per application; the layer row with a swatch; the dispatch over sections from a list of label and function.
- **`kinetra_lab` session steps** (need the runtime): the rows while the menu shows, the input a session reads while the menu has the keys, and a function template that runs a callable under the tick budget and records what it returns as the ticks run. i4sim's count, which starts again after a restart, stays in the callable it passes.
- **Route polyline:** one function template over the mapping to the screen, next to the debug layers in `kinetra_lab/under_bodies.h`.
- **Command line:** one function template over the number type, with a range and the caller's message; `inspector_argument` becomes a call of it. A guess: the launcher's `main.cpp` can use it, which needs a check of what `kinetra` links. The `--inspect` loop becomes one function template over the advance and inspect callables.
- **Tests:** a passing tally in `kinetra_lab_testing`; Demo's `wall()` and `mover()` in Demo's own test helpers.
- **i4sim's choice lists** keep their rule that a choice equal to the current value only closes the list, because configuring motion replans every route: the rule stays inside the callable i4sim passes.

### Order

1. Kinetra: the two additions with their tests, then the sentence in the conventions.
2. Lab: one refactoring per commit, each built and tested before the next: test helpers, debug menus, command line, session steps, route polyline, the tour on the engine's step.
3. Roadmap items for the later phases, in both roadmaps.

## Affected areas

- Kinetra: `include/kinetra/view/debug_menu.h`, `include/kinetra/runtime/launcher.h`, `src/runtime/launcher.cpp`, their tests, `docs/conventions.md`, the module READMEs that list these types.
- Lab: `labs/shared/`, the three `debug` sources, the three `session.cpp`, the three renderers, four `main.cpp` (the launcher's included), `labs/i4sim/tests/sweep_main.cpp`, `tools/capture/src/tour/tour.cpp`, the passing and showcase tests, the READMEs that name the moved functions, `docs/roadmap.md`, the `external/Kinetra` pointer.
- Public API: additions to `kinetra::DebugFolds` and `kinetra::SessionHost`. No blueprint field, command-line option or error text changes.

## Test plan

Level: **Full**, since the change holds presentation code, every `main.cpp`, the launcher loop and the pointer.

- Safety net first: the suites of the touched areas pass before the first step. Where a row of a debug menu or an error text has no test, a characterization test comes first, in its own commit.
- New engine code gets its own cases: a choice list that opens, lists its values, marks the current one, applies a choice and closes; the host's step for each of the three requests.
- Each shared Lab function gets a case in `labs/shared/tests/shared_tests.cpp`.
- After every step: the targeted build and tests of the area from [Lab's table](../../tools/verify/impact.md).
- Before the pull requests: the golden, fingerprint and characterization suites of the three applications and the capture tests, unchanged.

## Review

## Verification

## Pull request

## Open points

- Later phases, as roadmap items: Dotio (`Application`, `World`, `TrackerData`, the unused virtual functions), Demo (`Scene`), the capture tool's `Tour`, i4sim (`MotionStep`, `FactoryController`, `SimulationCore`) after #192 and the two items of *Next*, and the engine (`Runtime`, `World::step`, `debug_view.h`).
