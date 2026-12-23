# How the labs store documents and large files

A file written today will be read by a program from next month, and the other way around. It may also be half written, or edited by hand. This page tells how the labs store data so that none of that loses anything: small data as versioned documents, large files within a budget, and long records line by line.

## Table of contents

- [Documents](#documents)
- [Large entries](#large-entries)
- [Line files](#line-files)

[Saved data](Shared-saved-data) · [Documentation index](Home)

## Documents

A *document* is a piece of JSON that says what it is and which version of it:

```json
{ "format": "kinetra-lab.settings", "version": 1, "data": { "calm_mode": true } }
```

When the shape of the data changes, you add a *migration*: a small function that turns the old shape into the new one. The version of a format is one more than its number of migrations, so you cannot forget to raise it. A file that is three versions old goes through three migrations in a row.

Reading never fails with an error. It ends in one of five ways:

```mermaid
flowchart LR
    Read["Read an entry"] -->|not there| Fresh["Start with the defaults"]
    Read -->|this version| Current["Use it"]
    Read -->|older| Migrated["Bring it up to date, use it"]
    Read -->|newer| Newer["Use the defaults,<br/>leave the file alone"]
    Read -->|broken| Aside["Set it aside,<br/>use the defaults"]
```

*Takeaway:* nothing a person had is ever overwritten without a copy, whatever is in the file.

- **A newer file** comes from a newer program that you ran before. This older one does not understand it. It runs with its defaults and saves nothing in that place, so when you go back to the newer program everything is still there.
- **A broken file** is renamed to the same name with `.unreadable` behind it, where you can look at it. Only the latest is kept. If there is no room for that copy, the file stays where it is and is not overwritten.

A write checks for a broken file first as well. A program that writes without having read thus cannot destroy the evidence.

The code is `Document` in [storage.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/storage.h). `Document::read` returns the data together with the way it ended.

## Large entries

A replay or a saved world is a large block of bytes, and there is a new one after every round. Without a limit they would fill a disk, and in a browser they would be the end of all saving. So each family of large files has a *budget*: a number of bytes and, if you want, a number of files. Small files that keep coming, such as Reversi's games, have one too.

| Family | Kept |
| --- | --- |
| Dotio's replays | The last 10, and the best of each difficulty. At most 200 MB on a desktop, 2 MB in a browser |
| Evo's generations and worlds | At most 200 MB together, however many |
| Reversi's [games](Reversi-games#which-games-are-kept) | The last 200, at most 1 MB |
| [GIFs](Launcher-overlays-gif) of the last ten seconds, on a desktop | The last 50, at most 200 MB |

A new file is stored first; then the oldest are removed until the family fits again (`write_within()`). Two kinds are never removed: the one just written, and those that are *pinned*, such as your best round. A budget can also say which files belong to the family (`Budget::counted`); any other file in the folder is neither counted nor removed. A file that is larger than the whole budget is refused, and so is one that [the store refuses](Shared-saved-data#stores).

"Oldest" is read from the name, not from the date of the file, because a date changes when you copy a folder. The names must therefore start with the time: `kinetra_lab::time_stamp()` gives it as `YYYYMMDD-HHMMSS`, in UTC. Numbers in a name count by their value, so of the copies made in one second `-2` goes before `-10`. The numbers of the table stand in one place, `kinetra_lab::budgets`.

## Line files

Some records grow during a whole run. Evo can write down everything that happens in a world, one line at a time, for hours. A store is wrong for that: it would rewrite the whole file for each new line.

`kinetra_lab::LineFiles` is a folder of files that only grow. You open a file by name, which starts it empty, also when it existed. You then add lines. A name must follow the rules of [a store's names](Shared-saved-data#stores), so `../x` is refused; missing folders are made.

Three things to know when you use it:

- lines end in `\n` on every system, so the same run gives the same file on Windows and on Linux;
- a folder or file that cannot be made throws at once, with the reason, but a disk that fills up later does not: ask `written()` at the end whether every line arrived;
- `flush()` writes everything to disk now; the files close with the object.

The rules of a lab never open these files. They hand out lines of text to whoever wants them, and the program around them decides that they go to a file. That is how Evo's [observed runs](Evo-reference) work.
