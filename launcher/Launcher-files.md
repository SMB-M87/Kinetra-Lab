# Your own scenes and data in the launcher

The launcher is also the place where your own files come in: scenes you wrote for Demo, and everything the labs remember about you. This page tells how to use both, and then the rules the code keeps so that no file of yours is ever lost or written over.

## Table of contents

- [Your data](#your-data)
- [Your scenes](#your-scenes)
- [Scenes in the browser](#scenes-in-the-browser)
- [Nothing is written over](#nothing-is-written-over)
- [How the rows get into a lab](#how-the-rows-get-into-a-lab)
- [Why a card keeps its place](#why-a-card-keeps-its-place)

[Bundled launcher](Launcher) · [Documentation index](Home)

## Your data

Records, settings and scenes live in one folder. In the settings of any lab you started from the launcher, a row below VOLUME leads to it:

- **On a desktop** there is DATA FOLDER, with the folder's name beside it. Press it and a notice explains that you can copy the folder to another computer, or delete a file to forget it. With `--data memory` it says NOT KEPT.
- **In the browser** there is no folder, so there are three rows. EXPORT downloads all of it as one file, and IMPORT takes such a file in. THIS BROWSER says how much there is and [whether the browser keeps it](Shared-saved-data#does-your-browser-keep-it) or may clear it; press it for what that means and what you can do.

After an import that brought something in, the page starts again, so that every lab reads its settings anew. [Moving your data](Shared-saved-data-moving) tells what an import replaces and what it leaves alone.

## Your scenes

A scene of Demo is a text file you can change, without building anything. The code for the cards that go with it is there, but switched off in the program for now, so today you start your scene with `--scene FILE`. [Your own scenes](Demo-scenes) is the guide for that.

With the cards on (`Options::scene_files`), Demo's page ends with two more:

- **SAVE AS FILE** shows the built-in scenes. Pick one and it is written to your data folder as a file, and a notice tells you where. That is your starting point: open it in a text editor and change what you like.
- **MY SCENES** lists your files. One that is right starts at a click. One with mistakes has a card as well, which does not start but lists them, five at most, and says how many more there are.

You need not restart after editing. Demo's page reads the folder every time it opens, so a file you saved, added, changed or removed shows at once. When you click a scene its file is read once more, so you always play the latest version.

## Scenes in the browser

There is no SAVE AS FILE on the web page. It would write into the browser's storage, where you could not reach the file with an editor. MY SCENES is there, and lists the scenes you brought in with IMPORT.

## Nothing is written over

- A name that is taken gets a number behind it, both for SAVE AS FILE and for an imported scene.
- A folder that cannot be read or written never ends the launcher. MY SCENES says why it could not list; a start or a save shows a notice, CANNOT START or NOT SAVED.
- A file that turns out to be broken only after it was listed gives a notice as well, not a crash.

A notice is a small panel that stays until you press Enter, Space, Escape or click. It then goes back to where you came from.

## How the rows get into a lab

A lab knows nothing about folders and exports. The launcher adds these rows from outside.

```mermaid
flowchart LR
    Launcher["The launcher"] -->|its rows| Memory["What a lab<br/>remembers for a run"]
    Memory --> Panel["The lab's settings panel"]
    Panel -->|a press| Notice["A notice in place<br/>of the lab"]
    Notice -->|closed| Panel
```

*Takeaway:* the lab shows rows it does not understand, and the launcher answers them.

It puts the rows in the memory it gives each lab (`GuideMemory::data_rows`), and wraps each session in another one that watches for a press (`WithMyData` in [my_data.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/include/launcher/my_data.h)). The notice then runs in the lab's place. When it closes, the lab goes on with its panel still open.

The lab stands still while a notice is open, but a [file dialog](Shared-saved-data-moving#taking-a-file-in) you opened before may still be there. If you choose a file in it then, the wrapper keeps the answer and gives it to the lab in the first frame after the notice, so your choice is not lost.

The wrapper also has a consequence for code around it. Code that gets a session from the launcher and wants the lab's own class must look inside the wrapper, with `WithMyData::lab()`. To keep tools simple, only the `kinetra` program switches the rows on (`Options::my_data`). Captures, tests and a lab started on its own have no rows and not this wrapper. Around it can stand one more, for the [GIF button](Launcher-overlays-gif#invariants-and-contracts).

The text beside a row can change while you play: the browser answers late, and your data grows. The settings panel, however, fixes its texts when it is made. So a lab holds its rows in a `kinetra_lab::DataRows` ([guide.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/guide.h)). At the press that opens the panel, `renewed()` asks the launcher for the rows again and says whether a text differs. Only then does the lab make a new panel, in which the lists of keys are folded shut again. Ask it before the panel handles the input, or the old text shows until the next time.

The rows' help cards are in each lab's own page of cards, like every other row's.

## Why a card keeps its place

The menu remembers the selected card by its number. If the list shifted while you were editing files, the selection would suddenly be on something else. So during one run of the launcher:

- the built-in scenes keep the first numbers;
- after them comes the scene of `--scene`, if any, then the SAVE AS FILE rows, then your scenes in the order in which they were first seen;
- a new file goes to the end;
- a file that disappears keeps its card, which now says that it is gone, until you start the launcher again.

Keep that in mind when you change `applications.cpp`: never remove a number, only add.
