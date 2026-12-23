# Keeping the floors you draw in i4sim

A factory you drew should still be there tomorrow, without you having to think of saving it. So every change you make in the editor is saved at once. Your floors stand on i4sim's start screen, where you can run, change, rename and delete them. This page tells how that works, what happens when saving fails or two windows are open, and which code does it.

## Table of contents

- [The start screen](#the-start-screen)
- [One floor](#one-floor)
- [Saving goes by itself](#saving-goes-by-itself)
- [When saving fails](#when-saving-fails)
- [Names](#names)
- [Two windows](#two-windows)
- [A file that cannot be opened](#a-file-that-cannot-be-opened)
- [Where the files are](#where-the-files-are)
- [Who does what](#who-does-what)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)
- [Tests](#tests)

[i4sim](I4sim) · [The editor](I4sim-editor) · [Playing i4sim](I4sim-playing) · [Documentation index](Home)

## The start screen

The cards stand in this order: **NEW FLOOR**, your own floors, the showcase scenes, and the factories that come with i4sim. Of your own floors the one you changed last comes first. Its card shows a drawing of the floor as it is and says when you changed it.

The launcher's page for i4sim has the same cards. There NEW FLOOR opens [the editor](I4sim-editor) and one of your floors opens i4sim with that floor's panel. A floor that comes with i4sim starts from there without a panel.

## One floor

Choose a card and a panel opens over the list, with a larger picture of the floor:

| Button | For | What it does |
| --- | --- | --- |
| RUN | Every floor | Starts the factory |
| EDIT | Yours | Opens it in the editor |
| EDIT A COPY | A floor that comes with i4sim | Makes a floor of your own from it, and leaves the original as it is |
| RENAME | Yours, once saved | Gives it another name |
| DELETE | Yours | Asks first |

A deleted floor cannot come back. So DELETE only asks, and then KEEP IT stands where DELETE was, with DELETE IT above it. Press twice by accident and you keep the floor.

A copy of a showcase scene is made without its scenario: its goals name movers that you may remove.

## Saving goes by itself

The editor saves after every change, also after UNDO and REDO. A drag or a line of walls is one change and is saved once, when you let go. Beside the floor's name you read how it stands:

- **saved at your first change:** you only opened a new floor or a copy. Leave now and no file remains, so looking around does not fill your list.
- **saved:** the file was written *and read back*, and holds the same floor. A full disk therefore never looks like a success.
- **not saved,** with the reason.
- **saved until you close the program:** this run [keeps nothing](Shared-saved-data#the-runs-store), for example with `--data memory`.

## When saving fails

The floor is not lost while i4sim is open. It stays in your list, and its card says that it is not saved and why. You can run it and go on editing. i4sim tries again at each change, each time the list is shown, and once more when it closes. Only a floor that still finds no room then is gone.

You can keep 100 floors. With more, a new one stays unsaved, and none is ever deleted to make room. Delete one yourself, and the waiting floor is saved.

## Names

A new floor is called MY FLOOR 1, or the first number that is free. RENAME takes at most 30 characters. Two of your floors cannot have the same name, and capitals make no difference: "Line A" and "LINE A" are the same.

A renamed floor keeps its file, and only the name inside changes. So there is never a moment with two files or none.

## Two windows

You can have i4sim open twice, on the same floors. Before each save it checks whether the file is still as this window left it:

```mermaid
flowchart TD
    Change["You change a floor"] --> Same{"Is the file as this<br/>window left it?"}
    Same -->|yes| Write["Save in that file"]
    Same -->|"no, changed elsewhere"| Next["Go on as a new floor<br/>with a free name"]
    Same -->|"no, deleted elsewhere"| Again["Save it again<br/>as a file"]
```

*Takeaway:* neither window writes over the work of the other, and you end up with both versions.

The editor says it when your floor goes on under another name. RENAME and DELETE do nothing to a floor that changed elsewhere. They say so and show the list as it is now, so a second try is about the floor you see.

## A file that cannot be opened

A file may be damaged, or made by a newer version. It keeps a card, last of your floors, with the reason and the name of the file. The card does not open, and i4sim never changes or deletes the file, because a newer version or a small repair may bring the floor back.

## Where the files are

Each floor is one [document](Shared-saved-data-documents) in your [data folder](Shared-saved-data#where-it-is), under `i4sim/floors/`, such as `my-floor-1.json`. It holds the moment of the last change and the floor in the [format of a blueprint](I4sim-blueprints). On the web page the floors are in the browser's storage, which [a browser may clear](Shared-saved-data#does-your-browser-keep-it). An [export](Shared-saved-data-moving#from-or-to-the-web-page) of your data takes them along.

## Who does what

- `FloorFiles` ([floor_files.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/presentation/floor_files.h)) lists, saves, renames and deletes, over any store. It knows names and files and no screen, and it holds the floors that could not be saved.
- `FloorDesk` ([floor_desk.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/presentation/detail/floor_desk.h)) knows which floor lies open. It follows the editor, and saves when that has recorded a change.
- `FloorPanel` ([floor_panel.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/presentation/detail/floor_panel.h)) is the panel, with its question and its text field.
- `own_cards` ([start_cards.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/presentation/start_cards.h)) makes the cards for both the start screen and the launcher, and `floor_picture` draws the floor on them.

They are in the presentation, because i4sim's logic does not touch files.

## Invariants and contracts

- **`save` returns true only after reading back.** Otherwise `trouble` says why, and you hand the floor to `keep_unsaved`, or it is gone from the list.
- **A floor is found by its file, or by its `unsaved_id`, never by its name.** Two windows can both have a MY FLOOR 1. `same_floor` compares them the right way.
- **`fresh` writes nothing.** The first `save` chooses the file.
- **`rename` and `remove` answer with a sentence for the player,** or with nothing when it worked.
- **`list` is also a new try** for everything that was not saved.

## Known limits

- **RENAME needs a keyboard.** A phone does not open its own for this field, so there the button is grey.
- **At most 10,000 cells.** A larger floor runs, but EDIT refuses it with the reason, and its file stays as it is.

## Tests

`floor_files_tests.cpp` tries names, broken and newer files, two windows, and stores that are full or refuse. `floor_start_tests.cpp` uses the start screen by mouse, finger and keys, on a desktop and a phone. Both are in `kinetra_i4sim_explain`. `kinetra_menu` checks the cards in the launcher.

```sh
ctest --preset dev -R '^kinetra_(i4sim_explain|menu):'
```
