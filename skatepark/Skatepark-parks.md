# Keeping the parks you build in Skatepark

A park you built should still be there tomorrow, and you may want more than one. The PARKS screen keeps them: you save the park you are building under a name, and open, copy, rename or remove the ones you have. You can also give a park to a friend as a file, and open one you were given. This page tells how that works, what happens to names and broken files, and which code does it.

## Table of contents

- [Saving a park](#saving-a-park)
- [The list](#the-list)
- [Names](#names)
- [Changes you did not save](#changes-you-did-not-save)
- [Giving a park to somebody else](#giving-a-park-to-somebody-else)
- [Opening a park you were given](#opening-a-park-you-were-given)
- [When something goes wrong](#when-something-goes-wrong)
- [Where the files are](#where-the-files-are)
- [Who does what](#who-does-what)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)
- [Tests](#tests)

[Skatepark](Skatepark) · [The BUILD screen](Skatepark-build) · [The park file](Skatepark-park-file) · [Documentation index](Home)

## Saving a park

Open [BUILD](Skatepark-build) with B, change something, and press P or the PARKS button. The top of the screen names the park in the builder, and says "not saved" when it has changed.

- **SAVE** writes the park to its own file, without a question, because saving often must be quick. A park that has no file yet gets one.
- **SAVE AS** makes a new park, and leaves the one you opened as it was.

P, Escape or BACK returns to BUILD. Saving is always your choice: riding never does it for you.

## The list

The park that comes with Skatepark stands first, as "Standard park". You can open and copy it, but never rename, remove or save over it, so you can always go back to it. Your own parks follow with their number of parts. "Park 2" comes before "Park 10".

Choose a park, then what to do with it:

- **OPEN** puts it in the builder. You stand at its flag, and UNDO starts empty, because it would otherwise bring back parts of the park before.
- **RENAME** gives it another name.
- **COPY** keeps a second one, with "copy" behind the name.
- **SHARE** saves it as a file [for somebody else](#giving-a-park-to-somebody-else).
- **REMOVE** asks first, because a removed park cannot be brought back. If it is the park in the builder, it stays there, not saved, and you can still save it again.

## Names

A new park gets the first free name: "Park 1", "Park 2" and so on. With a keyboard or a mouse you are asked for a name first; leave the field empty and it takes that free one. The screen has no letters to press, so with a finger or a controller the park is saved at once under the free name, and RENAME is not there.

| The name you type | What happens |
| --- | --- |
| Belongs to another of your parks | Saving asks whether to replace that park; RENAME refuses it |
| Belongs to a park that cannot be opened | Refused, so such a file is never replaced |
| Gives the same file name as another, such as "My park!" beside "My park" | Both are kept: the second file is `my-park-2.json` |
| Is "Standard park" | Refused |

A renamed park keeps its file, and only the name inside changes. So there is never a moment with two files or none, and the park keeps its place in the list.

## Changes you did not save

You are asked whether to save first when you open another park, and when you leave Skatepark with LAUNCHER or EXIT in the settings. Going back to the ride asks nothing, because the park stays in the builder.

```mermaid
flowchart TD
    Ask["Open another park, or leave"] --> Changed{"Changes that<br/>are not saved?"}
    Changed -->|no| Go["It happens"]
    Changed -->|yes| Question{"What do you want?"}
    Question -->|save first| Save{"Did saving work?"}
    Question -->|without saving| Go
    Question -->|back or stay| Stay["Nothing changes"]
    Save -->|yes| Go
    Save -->|no| Told["You read why,<br/>and nothing is lost"]
```

*Takeaway:* a change disappears only when you say so.

## Giving a park to somebody else

Choose one of your parks and press **SHARE**. The park is saved in your downloads as a file such as `skatepark-big-line.json`, and the screen names it. Send that file any way you like: it holds the parts and the start, and opens on any phone or computer with Skatepark.

SHARE is off in three cases, and the screen says why:

- **The standard park.** Everybody has it already. COPY it, and share the copy.
- **The park in the builder, while it has changes that are not saved.** Your friend would get something else than you see. SAVE it first.
- **A park that cannot be opened.**

## Opening a park you were given

Press **OPEN FILE** and choose the file. On a desktop you can also drop it on the window, even while you ride or build. The park is kept in your list first, and then opens in the builder. If the park there is not saved, you get [the same question](#changes-you-did-not-save) as always. BACK then leaves the new park in the list, for later.

Nothing of yours is ever replaced:

- **You already have a park of that name.** The new one gets a number: "Big line 2".
- **You already have this very park,** with the same name, parts and start. It is not kept twice, also when it got a number the first time.
- **You changed the park since, and open its file again.** SAVE FIRST keeps your changes under a new name, which the question tells you. Then the file opens as it came.
- **The file has no name for the park, or "Standard park".** It becomes the first free "Park 1", or "Standard park copy".

A file that is broken, comes from a newer version, is over 2 MB or [is too much to draw](#when-something-goes-wrong) is refused with the reason, and nothing is kept. Drop one file at a time, because several at once are refused together. A file you drop while a question is open waits for its turn.

## When something goes wrong

- **A file is broken, or from a newer version.** It stays in the list with "cannot be opened". Choose it to read [the reason](Skatepark-park-file#what-a-refusal-says). Only REMOVE works on it. The lab never deletes it by itself, because an update or a small repair may bring it back.
- **The disk is full or refuses.** The screen says so. The park stays in the builder and the old file as it was.
- **The park has no floor left under its start.** It cannot be saved until there is one.
- **A park is too much to draw:** more than 200 parts or 124,000 triangles, or a terrain too large for one mesh. It is not opened, because [a phone could not draw it](Skatepark-build#how-full-a-park-can-be).

## Where the files are

Each park is one [park file](Skatepark-park-file) in your [data folder](Shared-saved-data#where-it-is), under `skatepark/scenes/`. On the web page they are in the browser's storage, which [a browser may clear](Shared-saved-data#does-your-browser-keep-it). An [export](Shared-saved-data-moving#from-or-to-the-web-page) of your data takes them along.

## Who does what

Three types share the work. `ParkShelf` ([park_shelf.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/park_shelf.h)) knows files and names and no window. `ParksScreen` ([parks_screen.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/presentation/parks_screen.h)) knows buttons, questions and which park is in the builder. `ParkFiles` ([park_files.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/presentation/park_files.h)) lets files in and out, with the [file picker](Shared-saved-data-moving#taking-a-file-in) and the [download](Shared-saved-data-moving#handing-out-a-file) that all labs share. It listens in every frame, so a dropped file opens the PARKS screen by itself.

A long list must not stop the picture. So `look()` only lists the files, and `read_next()` reads one of them in each frame. Until its turn a park shows "...". Checking whether a name is free needs all names, so that reads the rest at once.

## Invariants and contracts

- **`keep` never replaces a file;** it takes a free file name. `replace` does, so ask the player first.
- **`bring` is for a park from outside.** It answers with the park you already have when that is the same one, and otherwise keeps the new one under a free name.
- **A `Shelved` that is not `done()` changed nothing,** and its `message` is a sentence for the player.
- **`open` reads the file again,** so a file that changed since it was listed is checked as it is now.
- **`unsaved` compares the parts** with those last saved or opened.

## Known limits

- **Dropping a file on the web page does not open it.** Use OPEN FILE there.
- **OPEN FILE does nothing with a controller in a browser,** which shows its list of files only after a click, a tap or a key.
- **SHARE does not open a phone's own share menu.** Send the file from your downloads.
- **No other name without a keyboard.** On a phone a park keeps the name it got.
- **Closing the window or the browser tab does not ask** about changes that are not saved. Save first.

## Tests

`park_shelf_tests.cpp` tries names and files, also with a store that is full or refuses. `parks_screen_tests.cpp` does everything by keys, controller, mouse and finger, and `parks_sharing_tests.cpp` hands a park from one player to another.

```sh
ctest --preset dev -R '^kinetra_skatepark_(park_file|play):'
```
