# Keeping the parks you build in Skatepark

A park you built should still be there tomorrow, and you may want more than one. The PARKS screen keeps them: you save the park you are building under a name, and open, copy, rename or remove the ones you have. What you did not save is not lost either: the lab keeps a copy and offers it at the next start. This page tells how that works, what happens to names and broken files, and which code does it. You can also [share a park as a file](Skatepark-parks-sharing).

## Table of contents

- [Saving a park](#saving-a-park)
- [The list](#the-list)
- [Names](#names)
- [Changes you did not save](#changes-you-did-not-save)
- [After closing without saving](#after-closing-without-saving)
- [When something goes wrong](#when-something-goes-wrong)
- [Where the files are](#where-the-files-are)
- [Who does what](#who-does-what)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)
- [Tests](#tests)

[Skatepark](Skatepark) · [The BUILD screen](Skatepark-build) · [The park file](Skatepark-park-file) · [Documentation index](Home)

Subpage: [Sharing a park as a file](Skatepark-parks-sharing)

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
- **SHARE** saves it as a file [for somebody else](Skatepark-parks-sharing).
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

You are asked whether to save first when you open another park, and when you leave Skatepark with LAUNCHER or EXIT in the settings. Going back to the ride asks nothing, because the park stays in the builder. When you leave from [WATCH](Skatepark-watch), you first return to your ride and get the question there.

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

## After closing without saving

Closing the window or the browser tab asks nothing, and a phone may stop the page by itself. So while the park has changes that are not saved, the lab keeps a copy of it. It writes the first change at once, then at most once every 3 seconds, and once more when the session closes. A page that is stopped without warning loses at most the last 3 seconds.

At the next start you read "Go on with the changes you did not save in ...?", with three answers:

- **GO ON WITH IT** opens the park in the builder, where you left off. UNDO starts empty. SAVE still writes to the park the copy came from. If that one is gone, damaged or has another name by then, SAVE makes a new park. If it only cannot be read at that moment, you read "could not be read: try again" and the question stays, so you do not end with two parks.
- **THROW IT AWAY** removes the copy.
- **NOT NOW**, or Escape, lets you ride, and the copy stays. BUILD asks again before anything can be built over it.

A saved park is never touched before you press SAVE. The copy goes when nothing is left that is not saved: after SAVE, after OPEN or LEAVE WITHOUT SAVING, or when UNDO brings you back to the saved park.

A copy that is damaged, too much to draw or from a newer version is not opened. You read why, and only you can throw it away. Two windows share the one copy, and the last one to build wins.

## When something goes wrong

- **A file is broken, or from a newer version.** It stays in the list with "cannot be opened". Choose it to read [the reason](Skatepark-park-file#what-a-refusal-says). Only REMOVE works on it. The lab never deletes it by itself, because an update or a small repair may bring it back.
- **The disk is full or refuses.** The screen says so. The park stays in the builder and the old file as it was. When the copy of your changes cannot be written, PARKS says that too, and you can build on.
- **The copy could not be read at the start.** Nothing is offered then, and nothing is written over it. PARKS says that the park you are building is not kept, so save it.
- **The park has no floor left under its start.** It cannot be saved until there is one.
- **A park is too much to draw:** more than 200 parts or 124,000 triangles, or a terrain too large for one mesh. It is not opened, because [a phone could not draw it](Skatepark-build#how-full-a-park-can-be).

## Where the files are

Each park is one [park file](Skatepark-park-file) in your [data folder](Shared-saved-data#where-it-is), under `skatepark/scenes/`. The copy of what you did not save is `skatepark/unsaved.json` beside that folder, so it never shows up in the list. On the web page they are in the browser's storage, which [a browser may clear](Shared-saved-data#does-your-browser-keep-it). An [export](Shared-saved-data-moving#from-or-to-the-web-page) of your data takes them along.

## Who does what

Three types share the work. `ParkShelf` ([park_shelf.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/park_shelf.h)) knows files and names and no window. `ParksScreen` ([parks_screen.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/presentation/parks_screen.h)) knows buttons, questions and which park is in the builder. `UnsavedPark` ([unsaved_park.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/unsaved_park.h)) writes the copy and offers it. What lets files in and out is on [the page about sharing](Skatepark-parks-sharing#who-does-what).

A long list must not stop the picture. So `look()` only lists the files, and `read_next()` reads one of them in each frame. Until its turn a park shows "...". Checking whether a name is free needs all names, so that reads the rest at once.

## Invariants and contracts

- **`keep` never replaces a file;** it takes a free file name. `replace` does, so ask the player first.
- **A `Shelved` that is not `done()` changed nothing,** and its `message` is a sentence for the player.
- **`open` reads the file again,** so a file that changed since it was listed is checked as it is now.
- **`unsaved` compares the parts** with those last saved or opened.
- **Call `follow` in every frame and `close` at the end.** While a copy waits for an answer, `follow` writes nothing.
- **The copy is written without the full check of a save,** because that takes too long for a frame. Reading it back does the full check.
- **Previews and sessions without a store** read, write and offer no copy.

## Known limits

- **No other name without a keyboard.** On a phone a park keeps the name it got.
- **While the saved park cannot be read, GO ON WITH IT keeps refusing.** NOT NOW lets you ride, but BUILD asks again. Building then needs THROW IT AWAY, and that loses the copy.

## Tests

`park_shelf_tests.cpp` tries names and files, also with a store that is full or refuses. `parks_screen_tests.cpp` does everything by keys, controller, mouse and finger. `unsaved_park_tests.cpp` and `unsaved_offer_tests.cpp` close a session without saving and look for the park at the next start.

```sh
ctest --preset dev -R '^kinetra_skatepark_(park_file|play):'
```
