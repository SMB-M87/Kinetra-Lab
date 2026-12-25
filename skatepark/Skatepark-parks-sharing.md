# Sharing a Skatepark park as a file

You built a park that a friend has to ride. SHARE turns it into a file you can send, and OPEN FILE takes in one that somebody sent you. This page tells how both work, and why nothing of your own is ever replaced by a file from outside.

## Table of contents

- [Giving a park to somebody else](#giving-a-park-to-somebody-else)
- [Opening a park you were given](#opening-a-park-you-were-given)
- [Who does what](#who-does-what)
- [Known limits](#known-limits)
- [Tests](#tests)

[Keeping your parks](Skatepark-parks) · [The park file](Skatepark-park-file) · [Skatepark](Skatepark) · [Documentation index](Home)

## Giving a park to somebody else

Choose one of your parks and press **SHARE**. The park is saved in your downloads as a file such as `skatepark-big-line.json`, and the screen names it. Send that file any way you like: it holds the parts and the start, and opens on any phone or computer with Skatepark.

SHARE is off in three cases, and the screen says why:

- **The standard park.** Everybody has it already. COPY it, and share the copy.
- **The park in the builder, while it has changes that are not saved.** Your friend would get something else than you see. SAVE it first.
- **A park that cannot be opened.**

## Opening a park you were given

Press **OPEN FILE** and choose the file. On a desktop you can also drop it on the window, even while you ride, build or [watch](Skatepark-watch). The park is kept in your list first, and then opens in the builder. If the park there is not saved, you get [the same question](Skatepark-parks#changes-you-did-not-save) as always. BACK then leaves the new park in the list, for later.

Nothing of yours is ever replaced:

- **You already have a park of that name.** The new one gets a number: "Big line 2".
- **You already have this very park,** with the same name, parts and start. It is not kept twice, also when it got a number the first time.
- **You changed the park since, and open its file again.** SAVE FIRST keeps your changes under a new name, which the question tells you. Then the file opens as it came.
- **The file has no name for the park, or "Standard park".** It becomes the first free "Park 1", or "Standard park copy".

A file that is broken, comes from a newer version, is over 2 MB or [is too much to draw](Skatepark-parks#when-something-goes-wrong) is refused, and nothing is kept. The screen gives the reason first and the name of the file behind it, because a long name is cut off at the end and the advice has to stay.

Drop one file at a time: several at once are refused together, without their names. Files that you drop one after another, while a question is open, wait for their turn and are opened after your answer. When more than one of those is refused, you read the reason of each:

- **They share a reason.** You read it once, with the names behind it: "This file is not a park, or it is damaged. (broken.json, wrong.json)".
- **The reasons differ, or the names are too long to stand together.** The messages take turns, because a phone has no room for all of them. Each stays for six seconds and begins with its number, such as "1 of 3:". After the last the first comes back, until you do something else or drop another file.

Files also wait for the question about [a park you did not save](Skatepark-parks#after-closing-without-saving) at the start: GO ON WITH IT and THROW IT AWAY both open the file next. NOT NOW lets go of the file and says so, and the question stays; press it once more to ride.

## Who does what

`ParkFiles` ([park_files.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/presentation/park_files.h)) lets files in and out, with the [file picker](Shared-saved-data-moving#taking-a-file-in) and the [download](Shared-saved-data-moving#handing-out-a-file) that all labs share. It listens in every frame, so a dropped file opens the PARKS screen by itself.

The park itself goes through `ParkShelf::bring` ([park_shelf.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/park_shelf.h)). It answers with the park you already have when that is the same one, and otherwise keeps the new one under a free name.

## Known limits

- **Dropping a file on the web page does not open it.** Use OPEN FILE there.
- **OPEN FILE does nothing with a controller in a browser,** which shows its list of files only after a click, a tap or a key.
- **SHARE does not open a phone's own share menu.** Send the file from your downloads.

## Tests

`parks_sharing_tests.cpp` hands a park from one player to another, and drops files at every awkward moment.

```sh
ctest --preset dev -R '^kinetra_skatepark_play:'
```
