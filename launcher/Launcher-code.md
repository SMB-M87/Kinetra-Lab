# Changing the launcher's code

This page is for whoever changes the launcher: adds a lab or an option, or a card with its picture. The launcher itself is small. The menu, the loop and the switching between labs are the engine's; what is here only says which labs exist, how each is started and what stands on its cards.

## Table of contents

- [Who does what](#who-does-what)
- [Starting a lab](#starting-a-lab)
- [A lab started alone](#a-lab-started-alone)
- [Where to find it](#where-to-find-it)
- [Adding a lab](#adding-a-lab)
- [A scene for the untouched menu](#a-scene-for-the-untouched-menu)
- [Adding an option](#adding-an-option)
- [Cards and their pictures](#cards-and-their-pictures)
- [Tests](#tests)

[Bundled launcher](Launcher) · [Documentation index](Home)

## Who does what

```mermaid
flowchart LR
    Main["main.cpp:<br/>options and seed"] --> Apps["applications():<br/>one registration per lab"]
    Apps --> Demo
    Apps --> Dotio
    Apps --> I4sim["i4sim"]
    Apps --> Evo
    Apps --> Reversi
    Apps --> Skatepark
    Apps --> Run["Kinetra's run_launcher:<br/>menu and loop"]
    Main --> Run
```

*Takeaway:* the launcher decides which labs there are and in which order; each lab owns its session, and the engine owns the loop.

A *registration* holds everything the menu needs to know about a lab: its name and texts, its cards, its [theme](Shared-look), and two functions, one that makes a session and one that makes a preview.

## Starting a lab

Whenever a lab starts, its function puts the camera back at the origin, at the zoom that lab wants, and makes a new session from the options and the number of the chosen card. Evo is an exception: it leaves the zoom alone, because its session fits the camera to the world in its first frame.

Evo's cards start at once, because the schooling of their founder is compiled into the program. The first four stand for a place (`evo::Region`) in the [large world](Evo-habitats-regions); the fifth, OPEN WORLD, has no place and opens the [release's stored world](Evo-schools-and-duels-world). `evo_starts` in `applications.cpp` ties each card to its place and to its name for `--habitat`. Four cards fill a page, so OPEN WORLD is on the second.

The engine destroys the old session before it asks for the next. Dotio depends on that, because its world exists once in the program. The same holds for a preview, which is gone before a session starts.

If making a session fails, the launcher reports the error and ends. A preview that fails is only left out.

A preview gets `kinetra_lab::preview_memory()`: calm mode and sound as they are, a store in memory, and no saved settings. Return `nullptr` for a card that should keep its still.

## A lab started alone

A lab's own program, such as `kinetra_dotio`, makes its first session from its own command line and gives it to `launcher::run_alone()`. That runs the same loop with only that lab's registration. So its DIFFICULTY button opens the page of difficulties, and a pick there starts a new round with the same seed.

The program must make one memory for the whole run (`kinetra_lab::window_guide_memory()`, which also gives the lab its [GIF button](Launcher-overlays-gif#giving-a-lab-the-button)), build its first session with it and pass it on in `Options::guide`. Otherwise calm mode and sound would jump back at the second start.

In Evo a world you pick from that page takes the seed of the command line, also when the first world was loaded from a file with another.

## Where to find it

All of it is in [launcher/](https://github.com/SMB-M87/Kinetra-Lab/tree/main/launcher). The names below are both headers in `include/launcher/` and sources in `src/`:

- `applications`: the registrations, the cards of every lab, and the scene files;
- `alone`: a lab started on its own;
- `attract`: the [scenes that play over an untouched menu](Launcher#when-nobody-is-there);
- `my_data` and `notice`: the rows for your data and the panel that reports on them ([scenes and data](Launcher-files));
- `gif`: [saving the last ten seconds](Launcher-overlays-gif);
- `stills` and `png_reader`: the pictures on the cards;
- `main.cpp`: the options.

Everything except `main.cpp` and the pictures is the library `kinetra_sessions`, which the labs' programs and the [capture tool](Tools-capture) use too.

## Adding a lab

1. Add its value to `Variant`. The order there is the order in the menu.
2. Add its registration in `applications()`, and its presentation library to `kinetra_sessions` in [CMakeLists.txt](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/CMakeLists.txt).
3. Let its session derive from `kinetra_lab::Session`, return the request of its settings panel, set the title of the window to the lab's name, and describe itself in `status()`.
4. If it has a page of choices, pass `kinetra::LeaveAction` with a label and `SessionRequest::configurations` to its settings panel, as Demo does with SCENARIOS. The first button then leads to that page.
5. Give it a [scene for the untouched menu](#a-scene-for-the-untouched-menu).
6. Give its session the [GIF button](Launcher-overlays-gif#giving-a-lab-the-button), and add the lab to the two lists in `applications.cpp` that wrap it and name its files.
7. Extend `kinetra_menu` with the new name, and add its scenes to the [capture tool](Tools-capture).

## A scene for the untouched menu

Left alone, the menu [plays the labs in turn](Launcher#when-nobody-is-there). `attract()` in [attract.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/src/attract.cpp) makes that list. For Demo, Dotio and i4sim a scene is the preview of one card, named by its label in `attract.h`. Evo's cards have no preview, so its scene starts the stored [world of four tribes](Evo-schools-and-duels-world) itself, on the same memory that forgets everything.

Choose a scene that keeps moving for 20 seconds without input, explains itself and fits a narrow window. A lab that waits for a player needs one: `PlayedDotio` wraps Dotio's session and gives it the input of its [scripted player](Tools-capture-scenes#a-player-for-dotio).

A scene that cannot start is passed over without a message. When i4sim's is missing, look first whether the folder `i4sim-blueprints` is beside the program.

## Adding an option

Add it to `Options`, read it in `main.cpp`, and use it in the function that makes the session. What a player can choose on a page should come from the lab, as Dotio's difficulties and Reversi's opponents do, not from the launcher. Evo is the exception: the launcher chooses which of its many worlds are worth a card.

## Cards and their pictures

Each card that starts something has a picture in [launcher/previews](https://github.com/SMB-M87/Kinetra-Lab/tree/main/launcher/previews), named after the lab and the card's label: `evo-one-line.png`. Three kinds of card in i4sim draw their own picture instead: NEW FLOOR, OPEN A FILE and [the floors you made](I4sim-floors). The others are built into the program, so there is nothing to install beside it. A picture is unpacked when it is first shown and then kept.

After adding or changing a card, make its picture with [capture_stills.sh](Tools-capture), giving it the names you want refreshed. `kinetra_menu` fails until every card has one, and also when a picture has no card. Then capture `launcher` and `ui-launcher` again.

The program reads the PNG files with a small reader of its own, so no build needs zlib. It takes what the capture tool writes: eight bits per color, with or without transparency, not interlaced, at most 8,192 pixels a side.

## Tests

- **`kinetra_menu`** needs the drawing code but no window. It holds the cards and their order, texts and pictures; the PNG reader; previews that write nothing; a scene over the untouched menu for every lab but Reversi and Skatepark, silent and without a write; settings that survive a second run; your scenes and your data, with broken files, full stores and names that are taken; and that the tallest settings panel fits every window.
- **`kinetra_graphics`** needs OpenGL. It plays every lab through the real loop: settings, pause, debug menu, the buttons that lead back, labs started alone, each world of Evo, and the web's rule that EXIT leads to the menu.
- **`kinetra_launcher:*`** starts the program with wrong options and checks the message and the exit code, before a window opens.
- **`kinetra_smoke:launcher*`** starts the program normally, each lab with seed 42, and lets it draw 120 pictures. One of them runs it twice over the same data folder, to see that Dotio's last difficulty is still there.

On the panel's height: Kinetra sizes the settings panel so that 440 of its own pixels fit in the window, and draws a taller panel smaller. The tallest, with every section open, takes at most 443 on the desktop and 479 in the browser, where it has more rows about your data. If you add a row, that test tells you when it grows past that.
