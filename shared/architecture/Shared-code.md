# The code that all labs share

The labs need the same small things: read the pause key, build the same settings panel, save a file, draw a route equally wide. That code is written once, in one folder that no lab owns. This page tells what belongs there and where to look for what you need.

## Table of contents

- [What belongs here](#what-belongs-here)
- [Two libraries](#two-libraries)
- [A session and its panels](#a-session-and-its-panels)
- [Files and settings](#files-and-settings)
- [Watching and driving a run](#watching-and-driving-a-run)
- [Drawing and comparing](#drawing-and-comparing)
- [Helpers for tests](#helpers-for-tests)

[Labs](Labs) · [Documentation index](Home)

## What belongs here

Something belongs in the shared folder when it is a *habit* of the labs: which key pauses, in which order the settings stand, what a log file is called. It may not know any lab: no word about enemies, movers or creatures.

A *mechanism* goes to Kinetra, even when a lab is its only user. Pausing itself is Kinetra's; that Space does it is Lab's. Many helpers here are therefore thin: they fill in Lab's choice for something Kinetra does. If you find yourself writing mathematics or a clever algorithm here, it is in the wrong repository ([scope](Work-agent-guide#scope)).

## Two libraries

The code is split by one question: does it touch files?

- **`kinetra_lab`** is a set of headers in [labs/shared/include/kinetra_lab](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/shared/include/kinetra_lab). A lab's rules may include only the headers that need no window.
- **`kinetra_lab_storage`** is a compiled library with everything that reads and writes files or JSON: saved data, settings, scene files and the run log. Only the code that draws, and the programs themselves, link it.

A lab's rules thus *cannot* open a file by accident. [Lab boundaries](Work-agent-guide#lab-boundaries) names exactly who may use what.

## A session and its panels

- **[session.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/session.h)**: the base of every lab's session. It sets that Escape does not close a lab's window unless the lab says so, and limits how many ticks a frame may run so the window stays responsive.
- **[input.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/input.h)**: the actions every lab knows, and their keys. A new action for all labs goes here ([touch and pointer](Shared-controls)).
- **[settings.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/settings.h)**: the rows of the settings panel in their fixed order, and calm mode ([panels](Launcher-overlays)).
- **[debug.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/debug.h)**: the rows every debug menu has, such as RUNNING, UPS and ZOOM, and the names that rows get in the log ([debug menu](Launcher-overlays-debug)).
- **[status.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/status.h)**: the items that every lab's strip of statistics has, UPS with its bar and Running or Paused, and names in sentence case ([what the bar tells](Launcher-overlays-time#when-the-computer-cannot-keep-up)).
- **[guide.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/guide.h)**: the `?` button, what a lab remembers during a run ([explain cards](Shared-cards)), and the view it is seen in ([the three views](Shared-views)).
- **[gif_button.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/gif_button.h)**: the GIF button in a lab's toolbar, and which presses it takes from the game ([saving a GIF](Launcher-overlays-gif#giving-a-lab-the-button)).
- **[sound.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/sound.h)**: the queue of sounds to play ([look and sound](Shared-look)).

The list of settings rows and the rows of the debug menu need no window to be built, so tests can read and press them directly.

## Files and settings

- **[storage.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/storage.h)**: the place where a run keeps its data, in a folder, in memory or in the browser; and paths with letters beyond plain English ([saved data](Shared-saved-data)).
- **[file_picker.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/file_picker.h)**: lets a person open a file, with one answer for a dropped file, the desktop's dialog and the browser's window ([taking a file in](Shared-saved-data-moving#taking-a-file-in)).
- **[saved_settings.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/saved_settings.h)**: the one list of settings that survive a restart ([saved settings](Shared-saved-data-settings)).
- **[scene_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/scene_file.h)**: scene files that a person edits, with every mistake reported by its place ([scene files](Shared-saved-data-scenes)).
- **[arguments.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/arguments.h)**: reads a number from the command line, strictly.

That strictness is on purpose. The standard function accepts `12abc` as 12, and turns a negative number into a huge one when the type has no sign. Here the whole text has to be the number: no space or plus sign in front, nothing behind it, no minus where it has no meaning, and a value that does not fit is refused.

## Watching and driving a run

- **[run_log.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/run_log.h)**: `--log`, and what is left behind when a run fails ([run log](Shared-diagnostics-log)).
- **[control.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/control.h)**: `--control-port`, through which a program steps a lab ([driving a run](Shared-diagnostics-control)).
- **[record.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/record.h)**: `--record` and `--replay` ([run records](Shared-diagnostics-records)).
- **[inspector_trace.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/inspector_trace.h)**: one line per tick about one object ([diagnostics](Shared-diagnostics#the-inspector-trace)).

## Drawing and comparing

[route.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/route.h) draws a route in the one width all labs use, 2.5 pixels.

[side_by_side.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/side_by_side.h) divides a window over two runs, A and B, with their measurements in between. On a wide window the halves stand beside each other, on an upright one above each other, and the measurements take at most a third. It also keeps the two in step: B is run until it has had as many ticks as A, and it stops if a step brings no tick, so a finished run cannot hang the other. [side_by_side_view.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/side_by_side_view.h) draws the measurements. Only i4sim uses this so far.

## Helpers for tests

Test programs share a second folder, [labs/shared/tests/include/kinetra_lab/testing](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/shared/tests/include/kinetra_lab/testing), built only with the tests:

- `test_support.h` counts the events of agents that let each other pass, and brings in the fingerprint of a run;
- `menu_ids.h` walks every section of a debug menu and collects the names of its rows, to check that each is valid and unique, and lists the rows whose [card](Shared-cards#naming-rows-and-settings) does not exist;
- `temporary_path.h` names a temporary file or folder that no other test gets, even one that runs at the same moment: the clock alone can give two parallel tests the same name, so `unique_temporary_path` adds the process id and a count. It creates nothing, and the test removes what it makes there;
- `touch_session.h` plays a session with fingers;
- `explain_session.h` plays a session and asks what its [explain cards](Shared-cards) cover: where a thing with a given card stands, whether the toolbar shows the right buttons in order without overlap, and what on the screen has no card. It can also click a thing by its card;
- `scene_views.h` holds the three [views](Shared-views) to run a test in, and gives the pixel where the top of a body is drawn;
- `page_storage.h` stands in for a [browser's storage](Shared-saved-data#stores), with as much room and the answer about keeping that a test wants;
- `device_words.h` finds words such as the name of a key in the texts of cards and settings;
- `path_measure.h` measures how smooth a path is, for the [experiments](Tools-bench): turning per length, sharpest curve and length per leg;
- `path_smoothing_names.h` and `guarantee_mutation_names.h` give settings the names an experiment file uses.

What only one lab's tests need stays with that lab, in its own `tests/include/<name>/testing/`.
