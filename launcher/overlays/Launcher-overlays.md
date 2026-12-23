# The panels you find in every lab

Demo and Evo could hardly be more different, and still you find the same buttons in the same corner, the same settings in the same order and the same menu for looking inside. Reversi, a board game, shows only the part of it that means something there. This page describes those panels: what each setting does, and what happens to the lab while a panel is open.

## Table of contents

- [The toolbar](#the-toolbar)
- [Settings policy](#settings-policy)
- [While the settings are open](#while-the-settings-are-open)
- [Time controls](#time-controls)
- [Debug menu](#debug-menu)
- [Switching systems off](#switching-systems-off)
- [Tests](#tests)

[Directory guide](Home) · [Project overview](Project-overview) · [Documentation index](Home)

Subpages: [Leaving a lab](Launcher-overlays-navigation) · [Time and speed](Launcher-overlays-time) · [Debug menu](Launcher-overlays-debug) · [Saving a GIF](Launcher-overlays-gif)

## The toolbar

Top left in every lab stand three buttons: SETTINGS, `?` for [help](Shared-cards), and GIF, which [saves the last ten seconds](Launcher-overlays-gif) as a small film. In debug mode a fourth appears beside them, DEBUG. There are no buttons for pausing: that is done with a key or in the debug menu. Only Skatepark has one, at the top right.

![Dotio's settings panel](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/dotio-settings.png)

The panels are drawn and handled by Kinetra ([launcher, sessions and overlays](https://github.com/SMB-M87/Kinetra/wiki/Engine-launcher-overlays)). Lab decides which rows there are, and does so in one place for all labs: `kinetra_lab::settings_rows()` in [settings.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/settings.h). A lab adds only its own lines of help. Reversi and Skatepark make a shorter list of their own.

## Settings policy

Ctrl or the SETTINGS button opens the panel. The first button leads [back to the lab's choices](Launcher-overlays-navigation), and then come the rows:

- **VIEW** shows the world in 2D, 2.5D or 3D; TAB goes to the next one, also with the panel shut ([the three views](Shared-views)). Only in Demo, Dotio, i4sim and Evo.
- **STATISTICS** shows a dark strip with numbers about the run: rates, counts, what is going on. Where it stands and what it tells is up to the lab. In Evo this opens the same sheet as its STATS button.
- **DEBUG MODE** shows what the bodies are thinking, adds the DEBUG button and lets you zoom further out. Shift+Ctrl switches it on as well.
- **FRAME TIMES** draws a graph at the top right with the time between the last 240 pictures. Use it when motion looks rough: it tells a picture that came late from a screen that shows them unevenly. Off by default.
- **CALM MODE** takes out flashes, shaking and quick transitions ([calm mode](Shared-look#calm-mode)). Off by default.
- **SOUND** and, below it, **VOLUME** ([sound](Shared-look#sound)). On by default, at 0.3.
- **DATA FOLDER**, or in the browser **EXPORT**, **IMPORT** and **THIS BROWSER**, only in the launcher ([scenes and data](Launcher-files)).
- **SIM CONTROLS** and **DEBUG CONTROLS** fold open and list the keys. The first differs per lab. The second starts with the same lines everywhere: Shift+Ctrl for the debug menu, the wheel for zooming, and the three keys for time.

Reversi has no statistics, no debug mode and no frame times, so those rows and DEBUG CONTROLS are missing there, and its keys are under CONTROLS. A switch that does nothing would only mislead. Skatepark leaves out the same rows but keeps FRAME TIMES, and adds HOUR, DETAIL, SHADOWS and FINE GRAIN for [its look](Skatepark-look#what-you-can-choose), and RIDERS while you [watch](Skatepark-watch#how-many-riders).

Calm mode and sound count for the whole run and survive a restart; the view does too, for each lab apart. STATISTICS, DEBUG MODE and FRAME TIMES start afresh every time ([saved settings](Shared-saved-data-settings)).

## While the settings are open

The lab stands still and nothing you press reaches it. Three details make that feel right:

- The click that closes the panel does nothing else. You do not shoot an arrow by closing the settings.
- Was the lab already paused before you opened the panel? Then it still is afterwards. The panel remembers what it found (`kinetra::ModalPause`).
- The debug menu hides, so there are never two panels on top of each other.

Ctrl works when you *release* it. Otherwise Shift+Ctrl would open both panels.

## Time controls

In debug mode **Space** pauses, **T** takes a single step and **V** slows down to a half, a quarter, an eighth and back. How many ticks and pictures a second you get is set in the debug menu. [Time and speed](Launcher-overlays-time) explains the difference between slowing down and computing less, and what happens when your computer cannot keep up.

## Debug menu

Shift+Ctrl opens a menu with everything about the lab that can be changed while it runs: time, what is drawn, the values the simulation reads, and its parts. Demo and i4sim start in debug mode, Dotio does not.

![Dotio in debug mode](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/dotio-debug.png)

[Debug menu](Launcher-overlays-debug) goes through its sections, the inspector and zooming.

## Switching systems off

What does the steering of the agents really add? Switch it off and look. The debug menu of each lab ends with a list of the parts a tick consists of, each with a check. It is a way to look, never a setting: no option can do it, and a run with something switched off says so in its status and in its trace. [Which parts you can switch off](Launcher-overlays-debug#switching-systems-off) and what a developer has to do for it is on the debug menu's page.

## Tests

The panel itself, its layout, its keys and its clicks are tested in Kinetra (`kinetra_settings_view`, `kinetra_launcher`). Here the tests check what Lab adds:

- `kinetra_lab`: the rows, the keys for moving and for time, and the common rows of the debug menu;
- `kinetra_demo_explain` and `kinetra_demo`: that the keys for time work in debug mode only, and that slow motion passes through the same states as full speed;
- `kinetra_demo_logic`, `kinetra_dotio` and `kinetra_i4sim_controller`: each lab's own menu and what its rows change;
- `kinetra_graphics` and each lab's graphics suite: the real panels in a real window.

A test clicks a row by its label, not by its position: `kinetra_lab::debug_row` finds it and `kinetra_lab::debug_row_point` gives the point to click, or says that the row lies below the window. A new row above it breaks nothing. The capture tool clicks the same way.
