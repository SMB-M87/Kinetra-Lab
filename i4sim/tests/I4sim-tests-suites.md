# What i4sim's suites cover

A test fails, or you wonder whether one exists for your case. This page goes through the factory by subject and tells which behavior is guarded, so that you know where to look and where to add yours.

## Table of contents

- [The factory's rules](#the-factorys-rules)
- [Traffic and standstills](#traffic-and-standstills)
- [Never touching](#never-touching)
- [Breaking things](#breaking-things)
- [Storing and repeating](#storing-and-repeating)
- [The controller](#the-controller)
- [Your own floors](#your-own-floors)
- [Drawing](#drawing)
- [Demonstrations](#demonstrations)

[i4sim's tests](I4sim-tests) · [i4sim](I4sim) · [Documentation index](Home)

## The factory's rules

`simulation_tests.cpp` is the largest file. Each case has a sentence as its name that says what should happen, so the list of cases reads as a description of the factory.

- **Loading a floor.** The five originals load, a group in the file becomes the movers it stands for, and a mistake gives a message with the file and the cause. JSON nested a million deep is an error and no crash.
- **Production.** Both recipes run to their end; a queue never holds more than it may; a stopped station pauses and goes on; one step takes exactly its time.
- **Time.** The default step converts every rule in seconds to the right number of ticks. With smaller steps the rules keep their length in seconds, and a mover still reaches a goal far away.
- **Goals and parking.** A goal you give is carried out or refused with a reason. Movers with an [enclosed parking place](I4sim-parking#shut-in-by-the-neighbors) wait at a place where they shut nobody in.
- **Steering.** Each profile copes with movers that come head-on and from the side. Showing forces and aids does not change the run.
- **Large floors.** `3840x2400` and `8640x4800` run with route recovery on. These also guard the limits of the searches in space.

## Traffic and standstills

Junctions, corridors, backing out and passing are tested from every direction: with a mover that is broken halfway, with the policy switched off halfway, and at the edges of what each policy accepts.

The remedies for standstills have a different kind of test. Several of these standstills were found in long runs and recorded; the tests start from such a recorded moment, or from a small floor with the same situation. They show the standstill without the remedy and require that the mover gets loose with it, or at least does not wait forever. That goes for parking traffic, make way, the departure check and right of way.

The diagnosis is guarded too: for recorded standstills the detector has to name the right reason.

## Never touching

The [safety stop](I4sim-safety#the-safety-stop) has cases for two movers that close in head-on, from the side, at an angle and corner to corner. They have to stop at the gap of 0.05 millimeters, at 200 and at 1600 steps per second. With the movers listed in reverse order the result has to be the same to the last bit, also for a column of five that brakes one after the other.

`contact_tests.cpp` looks for what nobody thought of. It runs every bundled factory for 100,000 ticks, once under the heaviest set of policies and once per steering profile, and accepts no contact at all. It also requires that products get finished, that the safety stop is an exception and not the way movers brake, and that nobody is left stranded after making way. It takes about a minute and has the label `soak`.

## Breaking things

`disruption_tests.cpp` breaks movers, stops stations, closes aisles and rushes orders:

- each disruption begins exactly at the next tick, and one that changes nothing is not kept;
- a closed aisle lets movers out by the nearer end and lets nobody in, also not by a detour;
- a rushed product goes to the front once, behind the product being worked on;
- the numbers of the recovery equal a slow, literal calculation of their definition.

The same disruptions at the same ticks give the same run, twice in a row.

`compare_tests.cpp` guards the [comparison](I4sim-comparison): two runs side by side equal two runs apart, through a pause, a change of speed, a restart and a disruption. Each choice in the list changes exactly its own setting.

## Storing and repeating

`snapshot_tests.cpp` stores six scenes at many moments, restores them, and lets the restored run and the original go on beside each other. Their complete state has to stay equal, not only the positions. A damaged snapshot has to be refused, wherever it is cut off. One snapshot is kept in the repository and has to be written back byte for byte; [after a change of the format](I4sim-changing#snapshots) you replace it.

`control_tests.cpp` drives a factory through the [agent channel](Shared-diagnostics#agent-channel): pause, step, inspect, break something, and check every answer. Runs recorded that way are played again, among them one that is kept in the repository.

The checks on the program itself, such as an option that is refused with the right words, are in [CMakeLists.txt](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/CMakeLists.txt) as separate CTest entries.

## The controller

`controller_tests.cpp` plays the factory with a keyboard and mouse that do not exist. Kinetra's `SyntheticInput` stands in for them, and the frames go through the controller in the same order as in the real window. In this way the rules of the window are tested without one:

- which key does what, and that the time keys work in debug mode only;
- loading, restarting and closing, also when the new file is broken;
- a click against a drag: a click selects at release, a drag selects nothing, the right button never moves the floor;
- every section and every row of the debug menu;
- the factory standing still while a panel is open.

`picking_tests.cpp` does the same for pointing, in 2D, 2.5D and 3D: a click selects what is [seen there](Shared-views#what-a-click-means), and a drag keeps the floor under the pointer.

A replay that fails cannot happen with a valid file, so that case plants a goal for a mover that does not exist. What the session itself does after such a failure is not covered.

## Your own floors

- **Editing.** `floor_edit_tests.cpp`, `floor_draft_tests.cpp` and `floor_rules_tests.cpp` try every edit and refusal, undo, and long rows of random edits. The simulation must still take the floor. `floor_format_tests.cpp` writes every floor and reads it back.
- **Problems.** `floor_problems_tests.cpp` requires that the editor calls a stop out of reach exactly when the simulation finds no route to it.
- **The screens.** `floor_editor_tests.cpp`, `floor_start_tests.cpp` and `floor_running_tests.cpp` press everything on [the editor](I4sim-editor) and [the start screen](I4sim-floors), without a window. `floor_files_tests.cpp` lets saving fail in every way it can, and `floor_share_tests.cpp` opens good, damaged and foreign files.
- **A run that goes on.** `floor_change_tests.cpp` [changes the floor](I4sim-floor-change#tests) at awkward moments, and `floor_change_orders_tests.cpp` checks that [no order is lost](I4sim-floor-change-orders).

## Drawing

`presentation_tests.cpp` and `compare_view_tests.cpp` need OpenGL, but no graphics card: a software driver does the drawing. They check that everything ends up where it should: the strip, the message card, the report, the RUN button, the buttons beside a selection, and the two halves of a comparison. They do that for a desktop window and for a phone held upright and sideways.

`scene_view_tests.cpp` draws the factory in each [view](Shared-views): every body stands where a click finds it, every layer draws, and a visit to the other views leaves the 2D picture as it was, pixel for pixel.

`explain_tests.cpp` turns on every layer and every policy and requires that nothing on screen is without a card. It needs the library that draws, but no window.

`feedback_tests.cpp` guards the [rings](I4sim-playing#rings-around-a-mover), also without a window: one ring per moment at the right mover, no more than sixteen, no old moments after a load or a restart, a ring that stands still in calm mode, and the same run with and without rings. Whether a ring is drawn at its mover is a case in `presentation_tests.cpp`.

Colors are checked elsewhere: `palette_tests.cpp` in the shared code requires that they stay apart for every kind of color vision.

No test compares a picture with a stored one, and none says whether it *looks* good or runs smoothly. For that, start the program. `I4SIM_CAPTURE=<file.ppm>` saves a frame to look at.

## Demonstrations

The [showcase scenes](I4sim-blueprints#showcase-scenes) are tests as well as demonstrations. For each, a case builds the same situation by hand and requires the same run, tick for tick. To see what a policy is good for, load its scene, turn it off under TRAFFIC and press `R`.

One situation has no scene of its own: a blocked exit behind a junction. You can make it yourself in the scene *junction-crossing*:

1. Pause as soon as it loads. Send the north mover to (900, 700) and the west mover to (300, 700), and let it run.
2. When the north mover stands still, send the west mover to (1100, 700). It waits in front of the junction, and `Exit` on the strip goes up: there is no room behind it.
3. Send the north mover on to (1250, 700). Now the other one may go.

Notice what is kept free: enough space to clear the junction, and not the whole corridor beyond it.
