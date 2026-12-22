# Moving your data to another computer

You have records, scenes and settings on one computer and want them on another, or you played in the browser and want to continue on the desktop. On a desktop that is copying a folder. A browser has no folder, so the web page can make a file of it. This page tells how, and what the code behind it takes care of.

## Table of contents

- [From desktop to desktop](#from-desktop-to-desktop)
- [From or to the web page](#from-or-to-the-web-page)
- [What an import does](#what-an-import-does)
- [Handing out a file](#handing-out-a-file)
- [Taking a file in](#taking-a-file-in)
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
- It is **all or nothing for a wrong file**: an export from a newer version, a file that is no export and no scene, or one larger than 64 MB changes nothing.
- A **notice** says what came in, or why nothing did, for example because the browser is full. Close the browser's window without a choice, or press Escape, and you are back in the lab at once.

An export leaves out three things: a former export, the copies of broken files that were set aside, which are of use only on the computer where it went wrong, and entries that are not valid text, which JSON cannot hold.

The export's format is `kinetra-lab.export`, version 1. The functions are `export_bundle()` and `import_bundle()`. What only a page can do, such as a download or starting again, is behind `PageFiles`, which is null on a desktop.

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

## Taking a file in

A friend's replay can reach Dotio in three ways. You drop it on the window, you choose it in your computer's file dialog, or you choose it in the browser's window. A lab should treat all three alike, so they give one answer, `TakenIn`:

| `state` | What happened | What comes with it |
| --- | --- | --- |
| `waiting` | Nothing in this frame | Nothing |
| `cancelled` | The person chose no file | Nothing |
| `chosen` | The file was read | `name` and `bytes` |
| `too_large` | It is over the limit and was not read | `name` and `refusal` |
| `failed` | It could not be read, or the dialog broke | `refusal`, and `name` if there is a file |

*Takeaway:* handle these five once, and it no longer matters where the file came from.

`refusal` is a sentence you can show as it is. `name` is without the folder, and `bytes` are exactly those of the file.

The one who asks is a `FilePicker` ([file_picker.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/file_picker.h)). You make it with what you want to have (`FileWanted`) and the run's `PageFiles`:

```cpp
kinetra_lab::FilePicker picker{{"Open a Dotio replay",
                                {{"Dotio replays", {"txt"}, "text/plain"}, {"Every file"}},
                                dotio::replay_file_limit},
                               files};
```

- **The title and the kinds** fill the desktop's dialog. A browser looks only at the extensions and the media type. Give both, or a phone may refuse to let anyone pick the file.
- **The limit** is yours to choose, and is checked before a byte is read. So a wrong choice of a huge file does no harm. A replay may be 8 MB, an import 64 MB.

A session then makes four calls:

1. **`ask()` in the frame of the press.** A browser opens its window only as a direct answer to a click or a key, so do not postpone this by a frame.
2. **`render(runtime)` in every drawn frame,** also when nobody asked. There it learns whether this computer has a dialog, and opens it. Until then `can_ask()` says no on a desktop; show the button only when it says yes.
3. **`take(input)` in every `advance()`,** for the answer. On a desktop it can be the answer to [another screen's dialog](https://github.com/SMB-M87/Kinetra/wiki/Engine-runtime-file-dialog#the-answer-has-no-sender), so judge a file by its content.
4. **`take_dropped(path)`** for each path in `input.dropped`.

Kinetra's page on [the file dialog](https://github.com/SMB-M87/Kinetra/wiki/Engine-runtime-file-dialog) tells which one appears and how a test gives its answer. If you only have a path, the function `take_in(path, limit)` in `storage.h` gives the same `TakenIn` without a window. `kinetra_lab_file_picker_tests` holds the ways in to the same answers.

## Where a download goes

On a desktop a lab can save a file in your downloads folder, as Dotio does with a replay. It finds that folder like this:

- **Windows:** `Downloads` in your user folder.
- **Linux:** `XDG_DOWNLOAD_DIR` when it is set to an absolute path; otherwise what your desktop has written in its `user-dirs.dirs`; otherwise `~/Downloads`.

That Linux file may be damaged or contain odd lines. Those are skipped, so the worst outcome is `~/Downloads`, never the folder you happened to start from. In the file, `$HOME` counts only as the start of a path in double quotes, and the last valid line wins.

A download never replaces a file. When the name is taken it becomes `name-2`, then `name-3`, up to 99 (`save_download()`, which `hand_out()` calls).

## Names in any alphabet

A data folder may be called `C:\Users\Zoë\data` or contain Japanese. On Windows that takes care, because a program there by default receives its command line in an old regional alphabet, and every letter outside it has already become a `?`.

So every program of the labs asks Windows for the wide version of its command line, and keeps all paths as UTF-8 inside. If you write a new program, start with `kinetra_lab::utf8_arguments()` instead of `argv`, open files with `utf8_path()` and show them with `utf8_text()`.

The tests start the programs with folders called `Zoë`, which the regional alphabet of the Windows test machines contains, and `Zoë Ζωή 東京`, which it does not (`ctest -R non-ascii`).
