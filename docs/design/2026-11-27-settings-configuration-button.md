# Configuration button in the settings panel

Status: implemented · Branch: Lab `ccr-7c409f6c-5786az`, Kinetra `feat/settings-configuration-button` · Related: [launcher and overlays](../launcher-overlays.md), [Kinetra's contract](../../external/Kinetra/docs/engine/launcher-overlays.md), Kinetra [ADR 0013](../../external/Kinetra/docs/decisions/0013-settings-overlay-in-kinetra.md) and [ADR 0014](../../external/Kinetra/docs/decisions/0014-session-navigation-requests.md)

Demo's SCENARIOS, Dotio's DIFFICULTY and i4sim's BLUEPRINTS leave a running session for the application's own choice of variant. They sit at the bottom of the debug menu, so a player without the debug mode cannot reach them. The user asked to move them to the settings panel: each takes the place of LAUNCHER in the panel's action row, and the pages they open get a LAUNCHER button, so the launcher stays one click further away.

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

- The three buttons are debug-menu rows: `labs/demo/src/debug_panel.cpp:137` (SCENARIOS), `labs/dotio/include/dotio/application.h:244` (DIFFICULTY) and `labs/i4sim/src/controller.cpp:478` (BLUEPRINTS). The debug menu shows only in the debug mode, and in i4sim with LAYERS open BLUEPRINTS falls below the edge of a window lower than about 650 pixels ([roadmap](../roadmap.md)).
- The settings panel is Kinetra's `SettingsOverlay`. Its action row is fixed: LAUNCHER (`SessionRequest::menu`), RESUME and EXIT (`external/Kinetra/src/runtime/settings_view.cpp:41`). An application cannot change a button.
- The launcher's configuration page has no clickable way back to the application list, only the M key (`external/Kinetra/src/runtime/launcher.cpp`, `LaunchMenu::update`), and i4sim's blueprint screen leaves for the launcher only on Escape or M (`labs/i4sim/src/presentation/blueprint_screen.cpp:52`). With LAUNCHER gone from the panel, a mouse user would have no visible way back to the launcher.

## Goals and non-goals

Goals:
1. The settings panel's action row reads SCENARIOS / RESUME / EXIT in Demo, DIFFICULTY / RESUME / EXIT in Dotio and BLUEPRINTS / RESUME / EXIT in i4sim, in every mode, debug mode on or off.
2. The first button closes the panel and leaves for the same place the debug-menu row did: the launcher's configuration page of the application with the running configuration selected (Demo, Dotio), or i4sim's blueprint screen.
3. The three debug-menu rows are gone.
4. The launcher's configuration page and i4sim's blueprint screen, on both its pages, have a clickable LAUNCHER button next to EXIT that returns to the launcher's application list.
5. An application that keeps the default still gets LAUNCHER / RESUME / EXIT, and the launcher's application list is unchanged.

Non-goals:
- Keyboard shortcuts for the new buttons; M and Escape keep what they do.
- Clicking debug-menu rows by label in the scripts that still click by number (roadmap item).

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Where the buttons go | In place of LAUNCHER in the settings panel's action row, per application | The user's choice: the row stays three buttons, and the launcher moves one level down to the page the button opens |
| Labels | SCENARIOS, DIFFICULTY, BLUEPRINTS, as in the debug menu | The user's choice |
| What a click does | The panel closes and the action runs | The user's choice; for i4sim it keeps the panel from staying over the blueprint screen |
| Direct executables (`kinetra_demo`, `kinetra_dotio`) | The button keeps the application's label and ends the program, as `run_session` does for every request | The panel looks the same in every way of starting a lab. LAUNCHER ended these programs too, and neither label has a page to go to without a launcher; Kinetra's runtime README keeps this as an open point. A flag through `create_session` would buy a different label for the same exit. Decided in review round 1 |
| A way back to the launcher | A clickable LAUNCHER button on the launcher's configuration page and on both pages of i4sim's blueprint screen | The user's choice: without it the launcher is reachable only by keyboard |
| Mechanism in Kinetra | `SettingsOverlay` takes an optional `LeaveAction {label, request}` for its first button, default `{"LAUNCHER", SessionRequest::menu}`; `request` is `menu` or `configurations` | Demo and Dotio already ask for `configurations`; with the request in the overlay their sessions just return `settings_.request()`. A callback would have kept a flag in every session |
| i4sim's request | i4sim serves `configurations` itself: it closes its blueprint and calls the new `SettingsOverlay::clear_request()` | i4sim's configuration page is its own blueprint screen, and the overlay outlives the blueprint; without a reset the next blueprint would close at once |
| Name of the first button's position | `SettingsOverlay::launcher_x` becomes `leave_x` | The button no longer always reads LAUNCHER; Lab is the only consumer and changes with it |
| LAUNCHER in `LaunchMenu` | `LaunchMenu` takes a `LauncherButton`: `configuration_page` (default) shows LAUNCHER on the configuration page, which returns to the application list as M does; `every_page` shows it on every page and only reports `launcher_requested()`, for a menu nested in a session such as i4sim's | One menu, two owners: the launcher navigates itself, a nested menu leaves through its session |
| Footer layout | Without LAUNCHER the footer is unchanged (PREVIOUS 50, EXIT 150, NEXT 250). With LAUNCHER: LAUNCHER 100 and EXIT 200; with paging PREVIOUS, LAUNCHER, EXIT and NEXT at 37.5, 112.5, 187.5 and 262.5. `LaunchMenu::footer_x(FooterButton)` returns a button's position on the current page; every footer button is clickable 36 panel pixels either side of its center | Four buttons fit the 300-pixel panel only at a quarter each; the old 40-pixel half width would overlap. Callers stop hard-coding 150 for EXIT |

No ADR: the row kinds of [ADR 0013](../../external/Kinetra/docs/decisions/0013-settings-overlay-in-kinetra.md) and the requests of [ADR 0014](../../external/Kinetra/docs/decisions/0014-session-navigation-requests.md) stay as they are; the overlay only lets an application choose the request its first button already makes.

## Design

**Kinetra.**
- `SettingsOverlay(rows, debug_mode, LeaveAction leave = {})`. The constructor throws `std::invalid_argument` for an empty label, a label wider than the button, or a request other than `menu` and `configurations`. A click on the first button sets `request()` to `leave.request` and closes the panel. `clear_request()` sets `request()` back to `none`, for a session that serves the request itself. The constants `leave_x`, `resume_x` and `exit_x` stay the button centers.
- `LaunchMenu(choices, heading, LauncherButton = configuration_page)`. `footer_x(FooterButton)` gives the panel x of PREVIOUS, LAUNCHER, EXIT or NEXT on the current page, or nothing when the page does not show it. On the configuration page, LAUNCHER leaves the page as M does; with `every_page`, LAUNCHER on any page sets `launcher_requested()`, which the owner consumes as it does `exit_requested()`.

**Lab.**
- Demo and Dotio pass `{"SCENARIOS", configurations}` and `{"DIFFICULTY", configurations}` to their overlays and return `settings_.request()`. `DebugPanel::scenarios_requested()` and `Application::difficulty_requested` go.
- i4sim passes `{"BLUEPRINTS", configurations}`. When the overlay asks for it, the session calls `FactoryController::close_later()` (the old BLUEPRINTS row's action, now public) and `clear_request()`; the next `begin_frame()` closes the blueprint, as before. Its blueprint screen builds its `LaunchMenu` with `every_page` and turns `launcher_requested()` into `ScreenAction::leave`.
- The capture tool's tour leaves a session through the first button and the configuration page's LAUNCHER; the `ui-launcher` clip returns to Demo's page through the settings panel.

```mermaid
flowchart LR
    Session["Running session"] -->|"settings: SCENARIOS / DIFFICULTY"| Page["Launcher configuration page"]
    Session -->|"settings: BLUEPRINTS"| Screen["i4sim blueprint screen"]
    Page -->|"LAUNCHER"| List["Launcher application list"]
    Screen -->|"LAUNCHER"| List
    Page -->|"EXIT"| End["Program ends"]
    Screen -->|"EXIT"| End
```

*Takeaway:* a running session leaves for its own choice of variant; the launcher is one click further, on that page.

## Affected areas

- Kinetra: `include/kinetra/runtime/settings_view.h`, `src/runtime/settings_view.cpp`, `include/kinetra/runtime/launcher.h`, `src/runtime/launcher.cpp`, `tests/settings_view_tests.cpp`, `tests/launcher_tests.cpp`, `tests/runtime_tests.cpp`, `tests/consumer/main.cpp`, `docs/engine/launcher-overlays.md`, the README's shared UI and its GIFs `ui-launcher`, `ui-settings`, `ui-inspector`.
- Lab: Demo (`debug_panel`, presentation session, tests), Dotio (`application.h`, presentation session, tests), i4sim (`controller`, presentation session, blueprint screen, tests), `launcher/tests/runtime_tests.cpp`, `kinetra_lab/session.h` and `launcher/applications.h` (comments), the capture tool's tour, UI clips, `smoke.cmake` and README, `docs/launcher-overlays.md`, `docs/architecture.md`, `README.md`, the launcher README, the three module READMEs and i4sim's test README, `docs/review-lessons.md`, the roadmap, the captures that show the debug menus, the settings panel and the configuration pages.

## Test plan

| Behavior | Test | Level |
| --- | --- | --- |
| A `LeaveAction` labels the first button, sets its request and closes the panel; the default is LAUNCHER and `menu`; invalid actions throw; `clear_request()` resets | `kinetra_settings_view` cases in `settings_view_tests.cpp` | Kinetra targeted |
| The configuration page shows LAUNCHER and returns to the list on a click; the list has no LAUNCHER; `every_page` reports `launcher_requested()` on both pages; footer positions with and without paging, and no overlap | `kinetra_launcher` cases in `launcher_tests.cpp` | Kinetra targeted |
| The drawn panel shows the first button's label; the drawn configuration page shows LAUNCHER | `kinetra_engine_graphics` cases in `runtime_tests.cpp` | Kinetra full (CI) |
| Demo's, Dotio's and i4sim's debug menus no longer have the row | `kinetra_demo`, `kinetra_dotio`, `kinetra_i4sim_controller` row-list cases | Lab targeted |
| Each settings panel's first button leaves for the configuration page (Demo, Dotio) or the blueprint screen (i4sim) with the debug mode off, and the next blueprint does not close | `kinetra_runtime_tests` and `kinetra_i4sim_presentation_tests` graphics cases | Lab full (CI) |
| i4sim's blueprint screen LAUNCHER leaves on both pages | `kinetra_i4sim_presentation_tests` | Lab full (CI) |
| The UI clips run to their end, and the tour's first seconds | `kinetra_capture_tests`, `kinetra_capture_smoke` | Lab full (CI) |
| The whole tour runs to its end | `kinetra_capture --tour /dev/null`, which CI does not run | Local |

## Review

`/code-review` at medium depth over both branch diffs found no bug and six nits, all fixed in a review commit in each repository:
- `kinetra_lab::Session` and `launcher::bindings` still said sessions leave through the settings panel's LAUNCHER; they name the three buttons and the page's LAUNCHER now.
- `LaunchMenu`'s class comment said LAUNCHER returns from the configuration page in every menu; it now says only the default `configuration_page` menu does, and a nested menu reports it.
- Kinetra's runtime README said the leave button ends a program without a launcher; it now adds "unless the session serves the request itself", as i4sim does.
- i4sim's `request()` still mapped the panel's `menu` request, which BLUEPRINTS can no longer make; the dead branch is gone.
- The tour's `click_menu_footer` computed a point whatever ran; it now throws unless the launcher menu or i4sim's blueprint screen shows.
- This document's status: `implemented`.

The full tour run, which CI does not run, then found one more: it had opened i4sim's debug menu to click BLUEPRINTS and used the still open menu for the next floor's MOTION rows. With BLUEPRINTS in the settings panel the menu stayed closed and the tour stopped; it now opens the menu once the floor has loaded. The lesson is in [review lessons](../wiki/Review-lessons.md#media-and-tools).

The copies check (`check_copies.py` with the old wordings `launcher_x`, `settings LAUNCHER`, `LAUNCHER gives`, `debug menu's SCENARIOS` and `DIFFICULTY`, `BLUEPRINTS entry`, `scenarios_requested`, `difficulty_requested`, `LAUNCHER / RESUME / EXIT`, `Launcher / Exit`, `LAUNCHER and EXIT`, `click_menu_page_exit`, `SCENARIOS row`, `last row`, `Escape or M`, `SessionRequest::menu` and others) found the launcher README's test table and its *last row* sentence, a duplicate row in [launcher and overlays](../launcher-overlays.md) and the i4sim test README; all changed. The hits left are this change's own new text, the dated design index and ADR 0013's context, which describes the panel as it was.

Agent review, round 1 (Kinetra#70 *Ready to merge*, Kinetra-Lab#147 *Fix first*, on 9bf793a):
- The tour's result was still "to follow": recorded in 3f4a218, which came after the reviewed head, and the test plan now credits CI only with the tour's first seconds and the full run to a local run.
- Five places still named the old debug-menu rows, outside Markdown or in another word order than the copies terms: the launcher README's *Add an application*, the architecture takeaway, the capture README, `smoke.cmake` and i4sim's `main.cpp`; fixed in eec9095. Both proposed lessons are in [review lessons](../wiki/Review-lessons.md) (63b7ab1).
- Question on the direct executables: settled in *Decisions*.
- Nits: the i4sim case clicks EXIT on the page it tests (4e18850); *Affected areas* lists every changed file. In Kinetra, `SettingsOverlay::request()`'s comment and the contract page say a request stays set until the host acts on it or the session clears it (Kinetra da98dfa, which the pointer follows).
- Left for later: `MenuLayout::footer_center()` keeps 150, the EXIT of a page without LAUNCHER, as its default, which is the gap between LAUNCHER and EXIT on a page with it. A Kinetra roadmap item drops the default in favor of `LaunchMenu::footer_x()`.

## Verification

Kinetra (`external/Kinetra`, branch `feat/settings-configuration-button`):
- `cmake --build --preset dev` and `ctest --preset dev`: 314 of 314 passed, no warnings.
- `cmake --build --preset graphics --target kinetra_engine_runtime_tests` and `SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 ctest --test-dir build-graphics -R kinetra_engine_graphics`: 23 of 23 passed.
- The external consumer with `CONSUMER_GRAPHICS=ON`: builds and exits 0.
- `python3 tools/check_docs.py`: all links resolve.

Lab:
- `cmake --build --preset dev`: no errors and no new warnings. `ctest --preset dev -LE soak -R '^kinetra_(demo:|dotio:|i4sim_controller|lab:|menu:|capture)'`: 183 of 183 passed.
- `cmake --build --preset graphics` and `ctest --preset graphics -L graphics`: 33 of 33 passed, among them the new `kinetra_i4sim_graphics` cases, the settings-panel case of `kinetra_graphics`, every `kinetra_smoke` run and `kinetra_capture_smoke`, which renders `ui-launcher` through the new path.
- The label check of the `kinetra_graphics` case fails when Demo's button is labeled LAUNCHER, so it tells the labels apart.
- `kinetra_capture --tour /dev/null`, which plays the whole tour with the changed script, and which CI does not run: the first run stopped in i4sim with "The debug menu has no row 'PROFILE'" (see *Review*); after the fix it plays to its end, 19117 frames, 318 s.
- After review round 1, with the pointer on Kinetra da98dfa: `cmake --build --preset dev` and `--preset graphics` without errors or new warnings, `ctest --preset graphics -L graphics` 33 of 33, `check_docs.py` in both repositories, and `git grep -n -i` on SCENARIOS, DIFFICULTY and BLUEPRINTS, every hit read.
- After merging `main` (the make-way showcase scene): `ctest --preset dev -LE soak -R '^kinetra_(demo:|dotio:|i4sim_controller|lab:|menu:|capture)'` 183 of 183 and `ctest --preset graphics -L graphics` 33 of 33 again. The pull request's CI (`changes`, `linux`, `windows`, `checks`) passed on the merge.
- `tools/capture/capture_media.sh` for the stale rows of both media tables. Changed and committed: `demo-debug`, `dotio-debug`, `i4sim-debug`, `demo-debug-clip`, `i4sim-debug-clip` (the debug menu's last row), `dotio-settings` (DIFFICULTY), `launcher-demo-scenarios`, `launcher-difficulty` (LAUNCHER beside EXIT), and Kinetra's `ui-launcher`, `ui-settings` and `ui-inspector`. `dotio-debug-clip` rendered identical. Every refreshed file was looked at.
- `python3 external/Kinetra/tools/check_docs.py`: all links resolve.
- Not run locally: the `ci`, `headless` and `windows` presets; the pull requests' CI covers them. Full level only when CI is green.

## Pull request

**Title:** feat(labs): SCENARIOS, DIFFICULTY and BLUEPRINTS in the settings panel

**Summary.** Demo's SCENARIOS, Dotio's DIFFICULTY and i4sim's BLUEPRINTS leave the debug menu and take the place of LAUNCHER in the settings panel, so they work in Debug Mode or not. The pages they open, the launcher's configuration page and i4sim's blueprint screen, get a LAUNCHER button next to EXIT.

**Changes.**
- Demo and Dotio: the settings panel's first button asks for `SessionRequest::configurations`; the `scenarios_requested` and `difficulty_requested` flags and their rows are gone.
- i4sim: BLUEPRINTS asks for `configurations`, which the session serves itself through `FactoryController::close_later()` and `SettingsOverlay::clear_request()`; the blueprint screen shows LAUNCHER on both pages.
- Tests: the row lists, a settings-panel case for Demo and Dotio with Debug Mode off and a drawn-label check, two i4sim graphics cases (BLUEPRINTS and the next blueprint; LAUNCHER and EXIT on both pages), and the controller case for `close_later()`.
- Capture tool: the tour and the `ui-launcher` clip leave through the settings panel and the page's LAUNCHER (`Tour::click_menu_footer`).
- Docs: the three module READMEs, the launcher README, [launcher and overlays](../launcher-overlays.md), [architecture](../architecture.md), the capture README, the roadmap item on menu rows, and the README's controls. Media: the captures listed under *Verification*.
- The Kinetra pointer moves to `feat/settings-configuration-button`.

**Design.** This document.

**Verification.** As in *Verification* above.

**Review notes.** i4sim serves the `configurations` request itself and clears it, because its overlay outlives the blueprint; the new graphics case checks that the next blueprint stays loaded. The README's settings line dropped "zoom", which the settings panel has not had since zoom moved to the debug menu.

**Dependencies and merge order.** Needs [Kinetra#70](https://github.com/SMB-M87/Kinetra/pull/70), which merges first, with a merge commit, not a squash, so the pointer stays reachable. Kinetra's `lab-pointer` workflow then moves Lab `main` to the Kinetra merge commit in a pointer-only pull request.

**Follow-up.** None.

## Open points

None.
