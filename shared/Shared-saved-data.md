# Saved data

What a Lab program keeps between runs: one store per run, the versioned documents on it, the settings a run keeps, and the scene files a person edits. All of it is `kinetra_lab_storage` ([storage.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/storage.h), [saved_settings.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/saved_settings.h), [scene_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/scene_file.h)), a library of its own beside the header-only `kinetra_lab`, so file I/O and JSON stay out of what logic links: only presentation targets and composition roots link it, never a logic target ([build boundaries](Shared-architecture#build-boundaries)).

## Table of contents

- [The run's store](#the-runs-store)
- [Stores](#stores)
- [Documents](#documents)
- [Large entries](#large-entries)
- [Line files](#line-files)
- [Paths outside ASCII](#paths-outside-ascii)
- [Moving it](#moving-it)
- [Saved settings](#saved-settings)
- [Scene files](#scene-files)
- [Tests](#tests)

[Labs](Labs) · [System architecture](Shared-architecture) · [Documentation index](Home)

## The run's store

```mermaid
flowchart LR
    Data["--data DIR or memory"] --> RunStore["run_store()"]
    Folder["data_folder()"] --> RunStore
    RunStore --> Memory["GuideMemory::store"]
    Memory --> Labs["every lab of the run: store_of()"]
    Tools["captures, bench, smoke runs, tests"] --> Mem["a MemoryStore"]
```

*Takeaway:* only a run a person started keeps anything; every tool and test keeps a `MemoryStore`, so a person's data never changes a picture, a fingerprint or a test.

- **One store for the run.** The guide's memory holds it (`GuideMemory::store`), like the accessibility and sound settings, so the launcher shares one store with every lab; a session reads it with `kinetra_lab::store_of()`, which gives a session made without a memory (a test) a `MemoryStore` of its own.
- **Who makes it.** Only the composition roots a person starts make the store of the data folder, with `kinetra_lab::run_store()` and the `--data DIR|memory` option every Lab executable takes: `kinetra` puts it in `launcher::Options::store`, which the launcher puts into each lab's fresh memory; `kinetra_demo`, `kinetra_dotio`, `kinetra_i4sim` and `kinetra_evo` put it into the one memory they share across their starts (`kinetra_lab::guide_memory()`); `kinetra_evo --record` keeps no memory, so a recording never depends on a person's data. A launcher preview gets `kinetra_lab::preview_memory()`: a `MemoryStore` of its own and no saved settings, so it reads none of the run's data and writes nothing ([launcher](Launcher#how-it-works)).
- **The data folder.** `%APPDATA%\Kinetra-Lab` on Windows; elsewhere `$XDG_DATA_HOME/kinetra-lab`, or `~/.local/share/kinetra-lab` when `XDG_DATA_HOME` is unset, empty or not an absolute path (the XDG rule) (`kinetra_lab::data_folder()`). `--data DIR` keeps the entries in `DIR`, `--data memory` keeps nothing, and an empty value (an unset variable in a script) never means the data folder. Nothing is made before the first write. Without a data folder, or when the browser refuses its storage, the run keeps a `MemoryStore`.
- **Captures and tests keep nothing.** The capture tool and its tour (`capture::capture_options()`), `kinetra_bench`, the smoke runs (`--data memory`) and every test keep a `MemoryStore`, the default of `GuideMemory` and `launcher::Options`.

## Stores

A `Store` holds named entries of text. Every name passes `valid_entry_name`, or the call throws before it touches anything: a relative path of segments split by `/`, each of `a-z 0-9 . _ -`, none empty, `.` or `..`, and not ending in `.tmp`, such as `dotio/record.json`. A write replaces an entry whole, and returns false when the backend has no room, leaving the old entry as it was; any other failure throws.

| Store | Where | What to know |
| --- | --- | --- |
| `MemoryStore` | In memory, for its own life | What every tool and test keeps |
| `FolderStore` | Entry `a/b.json` is the file `<root>/a/b.json` | A write goes to `<name>.tmp`, is flushed and renamed over `<name>`, so a crash or a failed write leaves the old file whole (no fsync: a power loss may still lose the latest write); a left-over `.tmp` is replaced by the next write. A file whose name is no entry name is neither listed nor touched |
| `WebStore` | The browser's `localStorage` (`labs/shared/src/storage_web.cpp`), entry `a/b.json` under the key `kinetra-lab/a/b.json` | The page's other keys are never read, listed or changed. About 5 MB per origin, which on GitHub Pages every project page of the account shares (Chromium had room for 4.8 MiB more in the check); a write to a full storage returns false. It keeps only well-formed UTF-8, the only text that crosses to a JavaScript string and back byte for byte. `tools/web/web_store.mjs` checks that an entry survives a reload ([web checks](Tools-web)) |

## Documents

A `Document` is a versioned JSON format kept in one entry, `{"format": <format>, "version": <n>, "data": …}`, with its chain of migrations: the current version is one more than the number of migrations, and migration `i` turns version `i + 1` into `i + 2`. Reading never throws for what an entry holds.

```mermaid
flowchart LR
    Read["Document::read(name)"] -->|no entry| Fresh["fresh: the fallback"]
    Read -->|current version| Current["read"]
    Read -->|older version| Migrated["migrated"]
    Read -->|newer build's| Newer["newer: the fallback, entry kept"]
    Read -->|no JSON, another format, failed migration| Aside["unreadable: set aside as name.unreadable"]
```

*Takeaway:* a newer build's entry is never written over, and a broken one is kept as evidence, never thrown away.

- **Setting aside.** An unreadable entry is renamed `<name>.unreadable`, replacing an earlier one; without room for the copy the entry stays where it is, so the evidence is never lost. A write sets aside an entry a read would set aside first, so a write without a read before it keeps the evidence too.
- **A newer build's entry** is left untouched by every write: the program runs on its fallback and saves nothing in that entry.
- **Dotio's presentation** keeps its record this way ([Dotio](Dotio)).

## Large entries

Replays, saved worlds and recordings are bytes, not documents, in families of entries under one prefix, each with a `kinetra_lab::Budget` (#475 step 6): at most so many bytes and, where set, so many entries.

- **Write, then trim.** `write_within()` stores an entry and then removes the family's oldest first (`trim()`), never a pinned one nor the entry just written, and refuses an entry larger than the whole budget. A rewrite of the same name does not count its old text.
- **Oldest first.** The oldest is the first by file name (after the last `/`), then by whole name, so such file names begin with `kinetra_lab::time_stamp()` (`YYYYMMDD-HHMMSS`, UTC).
- **One place for the numbers.** `kinetra_lab::budgets`, as O4's advice until a measurement says otherwise: Evo's saved generations and worlds share 200 MB under `evo/` (`kinetra_evo_saves`, [Evo's reference](Evo-reference#options)); Dotio's replays keep the last 10 and the best per difficulty pinned, in 200 MB on the desktop and 2 MB in a browser ([the replay](Dotio#the-replay), [#1126](https://github.com/SMB-M87/Kinetra-Lab/pull/1126)).

## Line files

A record that grows for a whole run, such as Evo's observatory (`--observe DIR`), is no `Store` entry, which would be rewritten whole on every line. `kinetra_lab::LineFiles` is a folder of files written line by line ([#1226](https://github.com/SMB-M87/Kinetra-Lab/pull/1226)), so the logic that makes the lines hands them out as text and never opens a file ([Lab boundaries](Work-agent-guide#lab-boundaries)).

- **The folder.** The constructor makes it with its parents, or throws `Cannot make <folder>: <reason>`.
- **`open(name)`** takes an entry name (`valid_entry_name`, so `../x` and absolute names are refused), makes a missing parent folder, and starts the file empty, also when it was open before; a file that cannot be made throws `Cannot write <file>`.
- **`line(name, text)`** appends `text` and `\n`, in binary, so the line ends are `\n` on every system; a name not opened throws.
- **`flush()`** flushes every file, and **`written()`** says whether every write so far succeeded. The files close with the object.

Evo adapts it as `evo::saves::ObservationFolder`, the observatory's sink ([observed runs](Evo-reference#observed-runs)), which keeps `kinetra_lab_storage` free of Evo.

## Paths outside ASCII

Every Lab executable reads its command line with `kinetra_lab::utf8_arguments()`, which on Windows takes the wide command line, since the narrow `argv` holds the code page and turns a letter outside it into `?` (#925); its paths are UTF-8 text, opened with `kinetra_lab::utf8_path()` and shown with `kinetra_lab::utf8_text()`, and `data_folder()` reads `APPDATA` wide too (#920). So `--data C:\Users\Zoë\data` and `--scene` with such a path work. The checks whose names end in `-non-ascii` (`ctest -R non-ascii`: `--scene` in the launcher and Demo, `--data` in the launcher and Dotio, `--blueprint` in i4sim, `--save` in Evo) run the programs with a folder named `Zoë`, in the code page of Windows' CI runners, and one named `Zoë Ζωή 東京`, outside it (`labs/shared/tests/non_ascii_arguments.cmake`).

## Moving it

MY DATA, rows of every lab's settings panel in the launcher (#475 step 5, #937, [launcher](Launcher#my-data)), moves a person's data to another computer:

- **The desktop.** DATA FOLDER names the data folder, which a person copies.
- **The web page**, whose storage is no folder. EXPORT downloads every entry as one file `kinetra-lab-data.json` (`kinetra_lab::export_bundle()`, format `kinetra-lab.export` version 1, each entry's text byte for byte), without the bundle's own entry, the `.unreadable` copies, which are this computer's evidence, and an entry that is not UTF-8, which a JSON string cannot hold. IMPORT takes such a file back through the browser's file picker (`kinetra_lab::import_bundle()`: an entry replaces one of the same name, the others stay; a bundle of a newer build, or no bundle, changes nothing; a scene file of Demo is kept under Demo's `scenes/` instead, `launcher::import_file()`, #502 step 6) and starts the page again, so every lab reads its settings anew. The page's download, picker and reload are `kinetra_lab::PageFiles` (`page_files()` in `storage_web.cpp`); a browser opens the picker only shortly after a click or a key. The launcher hands a session the page's `PageFiles` in `GuideMemory::files`, which Dotio's replays use for their download and OPEN A FILE.

**A file of the desktop** ([#1126](https://github.com/SMB-M87/Kinetra-Lab/pull/1126)). `downloads_folder()` is the user's downloads folder: `USERPROFILE\Downloads` on Windows; on Linux `XDG_DOWNLOAD_DIR` in the environment when it is an absolute path, else the `XDG_DOWNLOAD_DIR` line of `$XDG_CONFIG_HOME/user-dirs.dirs` (an absolute `XDG_CONFIG_HOME`, else `$HOME/.config`), the file the desktop keeps and `xdg-user-dir DOWNLOAD` reads, else `~/Downloads` ([#1135](https://github.com/SMB-M87/Kinetra-Lab/pull/1135)); an empty path when none is known. `user_dirs_download(text, home)` reads that file's text: a value is `"$HOME"`, `"$HOME/…"` or an absolute path in double quotes with backslash escapes, `"$HOME/"` is the home folder itself, the last such line wins, and any other line, a relative value among them, is skipped, so a broken file falls back to `~/Downloads` and never to the working folder. `downloads_folder(windows, variable, text_of)` is the testable form: the environment comes through an `EnvironmentVariable` and the file through a `TextOfFile`, which the real one reads up to 64 KB, so a test needs no file on disk and no real `HOME`. `save_download(folder, name, text)` writes a file there and never over one of the same name: it takes `name-2`, `name-3` up to 99, and returns the path or nothing. `read_text_file(path, limit)` reads a file a person opened, nothing when it is larger than the limit or cannot be read.

## Saved settings

A run keeps some settings for the next one ([#475](https://github.com/SMB-M87/Kinetra-Lab/issues/475), step 4), so a person who turned SOUND off need not do it again.

- **One list.** `kinetra_lab::saved_settings`, a `SavedSet`, names what is saved: CALM MODE, SOUND (on and volume), Dotio's last difficulty and Dotio's HUD places. A setting left out of it is neither read nor written: every function that reads or writes one takes the set as a parameter with this list as its default, and a test leaves each setting out. Never saved, so a restart is a clean start for debugging: VSync, STATISTICS, DEBUG MODE, FRAME TIMES, the debug menu's overlay rows and its cheats.
- **One file for the run's settings.** `settings.json` in the run's store, format `kinetra-lab.settings` version 1: `calm_mode` and `sound` (`on`, `volume`). The sound values have no defaults of their own: a reader passes Kinetra's (calm mode off, sound on at volume 0.3), so the defaults live in one place; `SoundSettings::ui` has no row and is not saved. A file of an earlier build may also hold `guides` by lab (`tour_seen`, `hints_gone`): reading ignores it, and the next write leaves it out (#938). Dotio keeps its last difficulty in its own `dotio/settings.json` ([Dotio](Dotio#saved-difficulty)) and its HUD places in `dotio/hud.json` ([Dotio](Dotio#hud-places)).
- **Read once, written on a change.** `kinetra_lab::RunSettings` ([guide.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/guide.h)) reads the file when the run starts: `kinetra` makes it in `main.cpp` (and gives the menu's clicks the saved SOUND), and `launcher::applications()` gives each lab a memory in it (`lab_memory(settings, lab)`) that shares the run's accessibility, sound and store; a lab started alone does the same with `guide_memory(store, lab)`. After every frame the guide calls `RunSettings::keep()`, which compares in place and writes the file only when CALM MODE or SOUND differs from what it holds: one write per change, whatever row changed it. Dotio's session writes `dotio/hud.json` itself, when a grip, a button or RESET HUD changes a place.
- **Two runs, one folder.** Two runs over one data folder, such as `kinetra` and `kinetra_dotio` side by side or two tabs of the web page, each write their own; CALM MODE and SOUND are the last writer's. A write the store refuses (a newer build's file, a full browser storage) counts as kept, so it is not tried again every frame.
- **Broken and newer files** follow the [document](#documents) rules: a file that does not read or decode is set aside as `settings.json.unreadable` and the run starts from Kinetra's defaults; a newer build's file is kept untouched, and nothing is saved this run.
- **Kept by a person's run only.** A memory without `RunSettings` (`GuideMemory::settings` null: every test that makes its own) writes nothing, Dotio's difficulty and HUD places included.

## Scene files

A person changes a lab's scene or balance in a JSON file and runs it without a build (SMB-M87/Kinetra-Lab#502). Every lab's file has one envelope; its `data` is the lab's own, because a maze and a factory share no fields. Presentation and composition roots read it; logic never does, it only holds the values a file decodes to.

```json
{
  "format": "demo.scene",
  "version": 1,
  "name": "Big maze",
  "summary": "Walls everywhere",
  "data": { "...": "the lab's own fields" }
}
```

```mermaid
flowchart LR
    Text[file text] -->|decode_scene| Envelope["DecodedScene: name, summary,<br/>data, status, problems"]
    Envelope -->|"data, '/data'"| Fields["the lab's reader<br/>on SceneFields"]
    Fields --> Values["logic values<br/>(DifficultySettings, …)"]
    Fields -->|every problem| Problems["SceneProblem:<br/>/data/agents/3/radius: 0.05 is below 0.2"]
    Envelope -->|envelope problems| Problems
```

*Takeaway:* the envelope and the lab's fields add to one list of problems, and a scene plays only when that list is empty.

- **Reading never moves a file.** `decode_scene(text, format, migrations)` is pure: it takes text, not a store. An older version is migrated as a [document's](#documents) is; a newer one is `newer`, with its name but no data, and only its version is reported, since it may hold fields this build does not know; broken JSON (one problem naming its line and column), another format, no `data` object or a failed migration is `unreadable`. Nothing is set aside as `.unreadable`, because the person is editing that file.
- **Strict fields, every problem.** A lab reads `data` with `SceneFields(&data, "/data", problems)`: `number` (finite), `integer` (`3.0` reads as 3, a fraction is a problem), `boolean`, `text`, `choice`, `vec2` (a point `[x, y]` inside an area, edges included), `object` and `array`, each with its range and the fallback an absent field takes, then `finish()`, which reports every field not asked for, so a misspelt field is a problem rather than silently its default. A wrong type, a non-finite number or a value out of range is a problem and takes the fallback; reading goes on, so a person fixes the whole file in one go. `where` is a JSON pointer: the object's pointer, `/`, the field's name (`~` and `/` as `~0` and `~1`), and `/<index>` for an array's element.
- **One text per value.** `encode_scene` writes the envelope's keys in a fixed order and those of `data` sorted, two-space indented, so a written file diffs well and a built-in written and read back is equal.
- **Where a person's scenes live.** `scene_entry(lab, name)` is `<lab>/scenes/<slug>.json` in the run's store; the slug is the name in `a-z 0-9` with every other run of characters one `-`, at most 40 characters (`Big Maze #2` gives `big-maze-2`). `user_scenes(store, lab, format, migrations, check)` lists them by name with their problems, the lab's `check` adding those of the data. The launcher lists them under MY SCENES and writes a built-in with SAVE AS FILE, never over an entry that exists ([launcher](Launcher#how-it-works)); the person's guide is [Your own scenes](Demo-scenes).

## Tests

| Suite | Guards |
| --- | --- |
| `kinetra_lab_storage_tests` | The same cases over a memory, a folder and a page store; the atomic write, a cut-off write's `.tmp`, line files (a nested folder, one line per call, an unopened or `../` name refused, a reopened file empty, a folder under a file) and a folder where a file belongs; documents with migrations, newer and unreadable entries, a full store; budgets trimming oldest first with pinned and spared entries; the data folder by the XDG rule and outside the code page; the downloads folder per system and from a `user-dirs.dirs` text (escapes, the last line, a relative or unclosed value, `$HOMEWORK`, the environment winning), a download that never overwrites, a text file read back within its limit; the export bundle and its import |
| `kinetra_lab_saved_settings_tests` | The list of what is saved, a round trip through a store, missing values kept from the fallback, an earlier build's `guides` dropped, broken and newer files |
| `kinetra_lab_scene_file_tests` | The envelope with its versions, migrations and broken files, reported and never moved; every field reader's problems; slugs and a person's scenes in a store |
| `tools/web/web_store.mjs` over the page `kinetra_lab_web_store_check` (web preset) | An entry, UTF-8 of every width and a NUL included, survives a reload of the page; IMPORT through the page's picker |
| `*-non-ascii` | The programs with a data folder or scene path outside ASCII and outside the code page |
