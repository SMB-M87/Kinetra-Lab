# Scene files: changing a scene without building

You can change a scene without being able to build the program: more agents, other walls, another gravity. You edit a text file, start it, and if something is wrong the program tells you every mistake at once, with its place. This page explains how such a file is built and read. To make one, go to [your own scenes](Demo-scenes).

## Table of contents

- [One envelope for every lab](#one-envelope-for-every-lab)
- [Every mistake, with its place](#every-mistake-with-its-place)
- [Strict on purpose](#strict-on-purpose)
- [The file is yours](#the-file-is-yours)
- [Where your scenes are](#where-your-scenes-are)
- [Reading fields in a new lab](#reading-fields-in-a-new-lab)

[Saved data](Shared-saved-data) · [Documentation index](Home)

## One envelope for every lab

A scene file is JSON with an *envelope* that is the same for every lab, and inside it the lab's own fields:

```json
{
  "format": "demo.scene",
  "version": 2,
  "name": "Big maze",
  "summary": "Walls everywhere",
  "data": { "...": "the lab's own fields" }
}
```

A maze and a factory have no fields in common, so nobody tries to make them alike. But the name, the summary for the card in the launcher and the version are handled once. Demo is the lab whose scene files you can play. Skatepark uses the same envelope for [its parks](Skatepark-park-file).

```mermaid
flowchart LR
    Text["The text of the file"] --> Envelope["Read the envelope"]
    Envelope --> Fields["The lab reads its fields"]
    Fields --> Values["A scene to play"]
    Envelope -->|mistakes| Problems["One list of problems"]
    Fields -->|mistakes| Problems
```

*Takeaway:* envelope and fields add to one list, and a scene plays only when that list is empty.

## Every mistake, with its place

Suppose the fourth agent in your file is too small. You get:

```text
/data/agents/3/radius: 0.05 is below 0.2
```

The first part is a path into the file: in `data`, in the list `agents`, the item with number 3 (counting starts at 0), the field `radius`. That notation is a standard, called a JSON pointer.

Reading does not stop there. The wrong value is replaced by a default for the time being and the rest is checked too, so you can repair the whole file in one go instead of starting the program ten times. Only when the file is no JSON at all is there a single message, with the line and the column where it went wrong.

## Strict on purpose

A field the lab does not know is a mistake as well. That may seem severe, but take someone who writes `raduis`. A forgiving reader would skip it, use the default radius and say nothing, and you would be staring at agents that ignore your change. Now you read that `raduis` is unknown.

In the same spirit, a number outside its range is reported, not quietly moved to the nearest allowed value; and where a whole number is asked, `3.0` is fine but `3.5` is not.

## The file is yours

Unlike other [saved data](Shared-saved-data-documents), a scene file is never renamed or moved when it is broken. You are probably editing it right now, and a file that disappears from under your editor is worse than a mistake.

An older file is brought up to date as it is read, in memory only. Of a newer one only the version is reported, not its fields: it may contain things this program does not know, and complaining about those would mislead you.

When the program writes a scene, with SAVE AS FILE, the keys always come in the same order and are indented by two spaces. Two versions of a file can therefore be compared line by line, and a built-in scene that is written and read again is the same scene.

## Where your scenes are

They are in the data folder under `<lab>/scenes/`. The file name follows from the scene's name: lower case, everything other than letters and digits becomes a single `-`, and at most 40 characters. `Big Maze #2` becomes `big-maze-2.json`. The launcher never writes over a file that exists. It can list them under MY SCENES, but that card is [switched off in the program](Launcher-files#your-scenes). Skatepark keeps its parks in such a folder too, and lists them on [a screen of its own](Skatepark-parks).

You start one with `--scene FILE`, from any folder.

## Reading fields in a new lab

The code is in [scene_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/scene_file.h). `decode_scene` takes text and returns the envelope, the data and the problems. It opens no file, so it is easy to test. The lab then reads its fields through `SceneFields`, which has a function for each kind: a number, a whole number, a yes or no, a text, one of a list, a point in an area, a nested object, a list. You give each its range and the value to use when the field is absent.

End with `finish()`. That is the call that reports the fields nobody asked for. Leave it out and spelling mistakes pass in silence again.

Only the presentation and the programs read files. The lab's rules get the values and never know where they came from.
