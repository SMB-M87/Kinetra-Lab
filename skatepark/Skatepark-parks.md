# Keeping the parks you build in Skatepark

A park you built should still be there tomorrow, and you may want more than one. The PARKS screen keeps them: you save the park you are building under a name, and open, copy, rename or remove the ones you have. This page tells how that works, what happens to names and broken files, and which code does it.

## Table of contents

- [Saving a park](#saving-a-park)
- [The list](#the-list)
- [Names](#names)
- [Changes you did not save](#changes-you-did-not-save)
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

## When something goes wrong

- **A file is broken, or from a newer version.** It stays in the list with "cannot be opened". Choose it to read [the reason](Skatepark-park-file#what-a-refusal-says). Only REMOVE works on it. The lab never deletes it by itself, because an update or a small repair may bring it back.
- **The disk is full or refuses.** The screen says so. The park stays in the builder and the old file as it was.
- **The park has no floor left under its start.** It cannot be saved until there is one.
- **A park has more than 200 parts or 124,000 triangles.** It is not opened, because [a phone could not draw it](Skatepark-build#how-full-a-park-can-be).

## Where the files are

Each park is one [park file](Skatepark-park-file) in your [data folder](Shared-saved-data#where-it-is), under `skatepark/scenes/`. On the web page they are in the browser's storage, which [a browser may clear](Shared-saved-data#does-your-browser-keep-it). An [export](Shared-saved-data-moving#from-or-to-the-web-page) of your data takes them along.

## Who does what

Two types share the work. `ParkShelf` ([park_shelf.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/park_shelf.h)) knows files and names and no window. `ParksScreen` ([parks_screen.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/presentation/parks_screen.h)) knows buttons, questions and which park is in the builder.

A long list must not stop the picture. So `look()` only lists the files, and `read_next()` reads one of them in each frame. Until its turn a park shows "...". Checking whether a name is free needs all names, so that reads the rest at once.

## Invariants and contracts

- **`keep` never replaces a file;** it takes a free file name. `replace` does, so ask the player first.
- **A `Shelved` that is not `done()` changed nothing,** and its `message` is a sentence for the player.
- **`open` reads the file again,** so a file that changed since it was listed is checked as it is now.
- **`unsaved` compares the parts** with those last saved or opened.

## Known limits

- **No other name without a keyboard.** On a phone a park keeps the name it got.
- **Closing the window or the browser tab does not ask** about changes that are not saved. Save first.

## Tests

`park_shelf_tests.cpp` tries names and files, also with a store that is full or refuses. `parks_screen_tests.cpp` does everything by keys, controller, mouse and finger.

```sh
ctest --preset dev -R '^kinetra_skatepark_(park_file|play):'
```
