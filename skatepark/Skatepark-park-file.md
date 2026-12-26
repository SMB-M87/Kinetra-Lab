# The park file of Skatepark

A park that somebody built should still be there tomorrow, and a friend should be able to open it. For that a park becomes a text file. This page tells what is in the file, what happens when a file is damaged or comes from elsewhere, and what to watch when you change the parts. You save and open parks on [the PARKS screen](Skatepark-parks).

## Table of contents

- [What is in the file](#what-is-in-the-file)
- [A file from a stranger](#a-file-from-a-stranger)
- [What a refusal says](#what-a-refusal-says)
- [Keeping a park in a store](#keeping-a-park-in-a-store)
- [Invariants and contracts](#invariants-and-contracts)
- [Common changes](#common-changes)

[Skatepark](Skatepark) · [Keeping your parks](Skatepark-parks) · [Documentation index](Home)

## What is in the file

A park file uses the [envelope of the scene files](Shared-saved-data-scenes#one-envelope-for-every-lab), with the format `skatepark.park`. Inside are the start of the ride and the list of parts. This is a whole park with one floor:

```json
{
  "format": "skatepark.park",
  "version": 1,
  "name": "My park",
  "summary": "",
  "data": {
    "start": { "place": [0, 0], "turn": 0 },
    "parts": [
      {
        "kind": "ground",
        "surface": "asphalt",
        "place": [0, 0],
        "base": 0,
        "turn": 0,
        "sizes": { "length": 200, "width": 100 }
      }
    ]
  }
}
```

The fields are those of [a part](Skatepark#where-a-part-stands). Each kind has exactly the sizes it uses. Grass also has a `grid` with its lines and heights.

A park that is written and read again is the same park, bit for bit. A length is therefore written as the shortest number that gives the same value back.

## A file from a stranger

A file can be cut off, edited by hand, or made to do harm. So reading believes nothing, and goes from cheap questions to expensive ones:

```mermaid
flowchart TD
    Text["The text of a file"] --> Size{"At most 2 MB, readable,<br/>not nested too deep?"}
    Size -->|yes| Envelope{"A park, of a version<br/>we know?"}
    Envelope -->|yes| Fields{"At most 200 parts, every<br/>field there and in range?"}
    Fields -->|yes| Rules{"No park_problems, and<br/>the start above a part?"}
    Rules -->|yes| Park["A park to ride"]
    Size -->|no| Refused["Refused, with a message"]
    Envelope -->|no| Refused
    Fields -->|no| Refused
    Rules -->|no| Refused
```

*Takeaway:* a file becomes a park only after every question, and each one can refuse it with a reason.

The limits have a reason too. 2 MB is what the largest possible field of grass needs. Two hundred parts are almost seven times the standard park, and a park of that size is still read and checked within a tenth of a second. Text nested more than 64 levels deep is refused before anything else looks at it, because a reader that follows every level can crash on it.

## What a refusal says

A player needs one sentence, and somebody who repairs the file needs the place of the mistake. `read_park` gives both: `message` for the player, and `problems` with [places in the file](Shared-saved-data-scenes#every-mistake-with-its-place), at most 20 of them.

| The file | The message |
| --- | --- |
| Is from a newer version | "This park was made with a newer version of Skatepark: update Skatepark to open it" |
| Is no park, or is cut off | "This file is not a park, or it is damaged" |
| Has a wrong, missing or unknown field | The same, then the place and what is wrong there |
| Breaks a rule of the park | "This park cannot be ridden: platform and bowl take the same place (parts 3 and 4)" |
| Is larger than 2 MB | "This file is too large to be a park" |

The numbers in a message count from 1, as people do. The places in `problems` count from 0, as the file format does.

A refused file gives no half park. A park with one ramp left out could look fine and send you into a gap.

## Keeping a park in a store

`save_park` and `load_park` do the same with a [store](Shared-saved-data#stores), the place where a lab keeps its data. `save_park` returns an empty text when it worked and otherwise the reason. It refuses to replace a park that a newer version made, because that would throw away what this version does not know.

`park_entry` makes the file name from the name of the park, [as for scenes](Shared-saved-data-scenes#where-your-scenes-are). Two names can give one file: "My park" and "my-park" do. `save_park` replaces what is there. For the player's own parks use the [`ParkShelf`](Skatepark-parks#who-does-what), which looks first and takes a free file name.

The calls are in [park_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/park_file.h), in the library `kinetra_skatepark_saves`. It stands beside the logic, which stays free of files.

## Invariants and contracts

- **What was written can be read.** `write_park` refuses the same parks as `read_park`, in the same words.
- **Look at `ridable()` before you use the park.** When it is false, `message` tells why and the park is empty. With `unread` set, the store failed and the file itself may be good, so let the player try again.
- **The start lies above a part.** BUILD [moves the start](Skatepark-build#the-start) when its floor goes, but a park without any floor has no place for it. Writing then says "its start is beside the park".
- **A park has a name,** of at most 60 bytes.
- **Read a file from somebody else with `read_park_from_outside`.** It skips a byte order mark, and turns control characters in the name into spaces, because that name is drawn on the screen and becomes a file name.
- **Reading does not count triangles.** A park can be good and still be too much to draw; the PARKS screen checks that when it opens one or takes one in.

## Common changes

**Rename a kind, a surface or a size.** Those names, in [parts.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/parts.cpp), are words in the files people have. A new name needs a new version of the format and a step that brings old files up to date. The test on `tests/records/every-part.park.json`, a file of version 1, fails when you forget.

**Check the reading.** The tests damage files in many ways and read them back:

```sh
ctest --preset dev -R '^kinetra_skatepark_park_file'
```
