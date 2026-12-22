# Moving your data to another computer

You have records, scenes and settings on one computer and want them on another, or you played in the browser and want to continue on the desktop. On a desktop that is copying a folder. A browser has no folder, so the web page can make a file of it. This page tells how, and what the code behind it takes care of.

## Table of contents

- [From desktop to desktop](#from-desktop-to-desktop)
- [From or to the web page](#from-or-to-the-web-page)
- [What an import does](#what-an-import-does)
- [Handing out a file](#handing-out-a-file)
- [Where a download goes](#where-a-download-goes)
- [Names in any alphabet](#names-in-any-alphabet)

[Saved data](Shared-saved-data) · [Documentation index](Home)

## From desktop to desktop

Open the settings of any lab in the launcher and press DATA FOLDER. A notice names the folder. Copy it to the same place on the other computer ([where that is](Shared-saved-data#where-it-is)), and you are done. To forget something, delete its file.

## From or to the web page

In the browser the same place in the settings has rows for a file instead:

- **EXPORT** downloads everything the page has kept, as one file `kinetra-lab-data.json`.
- **IMPORT** opens the browser's window for choosing a file, and takes such an export in.

You can import on another computer or in another browser. The page then starts again, so that every lab reads its settings anew instead of keeping what it read at the start.

IMPORT also takes a single [scene file](Shared-saved-data-scenes) of Demo. It goes to your scenes, under a free name.

Remember that the browser's storage belongs to that browser. Clear the site's data and your records are gone; an export is the only copy. The browser may even clear them by itself: the row THIS BROWSER, below these two, says [whether it does](Shared-saved-data#does-your-browser-keep-it).

## What an import does

- An entry in the file **replaces** the one with the same name. Everything else you had stays.
- It is **all or nothing for a wrong file**: an export from a newer version, or a file that is no export and no scene, changes nothing.
- A **full browser**, a closed window or Escape brings you back to the lab, with a notice of what happened.

An export leaves out three things: a former export, the copies of broken files that were set aside, which are of use only on the computer where it went wrong, and entries that are not valid text, which JSON cannot hold.

A browser opens its file window only as a direct answer to a click or a key. That is why the lab acts on this row in the very frame of the press. If you change that code, do not postpone it by a frame.

The export's format is `kinetra-lab.export`, version 1. The functions are `export_bundle()` and `import_bundle()`; what a page can do, download, choose a file and reload, is `PageFiles`. [Dotio's replays](Dotio-replay) use the same for OPEN A FILE.

## Handing out a file

Press DOWNLOAD on a replay in Dotio. In a browser that is a download of the page; on a desktop it is a file in your downloads folder. A lab should not have to make that choice itself, so one function does it, `hand_out()`:

```cpp
const auto handed = kinetra_lab::hand_out({name, text, "text/plain"},
                                          kinetra_lab::downloads_place(files));
```

You give it two things:

- **The file** (`Handout`): its name, its bytes and its media type, which tells a browser what kind of file it is. The bytes arrive exactly as given, so it need not be text. A replay is `text/plain`, an export `application/json`.
- **The place** (`HandoutPlace`): with a page, that page's download. Without one, a folder, and the name a person knows it by. `downloads_place()` fills it in for the downloads folder; a null page means the desktop.

The answer (`HandedOut`) holds a sentence you can show as it is, such as *Saved to* with the full path, or that it did not work. `refused` says whether it failed, and `path` is the file that was written, empty on a page.

## Where a download goes

On a desktop a lab can save a file in your downloads folder, as Dotio does with a replay. It finds that folder like this:

- **Windows:** `Downloads` in your user folder.
- **Linux:** `XDG_DOWNLOAD_DIR` when it is set to an absolute path; otherwise what your desktop has written in its `user-dirs.dirs`; otherwise `~/Downloads`.

That Linux file may be damaged or contain odd lines. Those are skipped, so the worst outcome is `~/Downloads`, never the folder you happened to start from. In the file, `$HOME` counts only as the start of a path in double quotes, and the last valid line wins.

A download never replaces a file. When the name is taken it becomes `name-2`, then `name-3`, up to 99 (`save_download()`, which `hand_out()` calls). A file you open is read only up to a limit, so a wrong choice of a huge file does no harm.

## Names in any alphabet

A data folder may be called `C:\Users\Zoë\data` or contain Japanese. On Windows that takes care, because a program there by default receives its command line in an old regional alphabet, and every letter outside it has already become a `?`.

So every program of the labs asks Windows for the wide version of its command line, and keeps all paths as UTF-8 inside. If you write a new program, start with `kinetra_lab::utf8_arguments()` instead of `argv`, open files with `utf8_path()` and show them with `utf8_text()`.

The tests start the programs with folders called `Zoë`, which the regional alphabet of the Windows test machines contains, and `Zoë Ζωή 東京`, which it does not (`ctest -R non-ascii`).
