#!/usr/bin/env python3
"""Writes the title and the description of the tour video from the tour's script.

The script is the JSON that `kinetra_capture --tour ... --script FILE` writes: the video's
chapters and spoken lines with the times of the picture. The description's chapter list uses
those times, so it cannot drift from the video. See tools/capture/README.md#the-tour-video.

Usage: tour_text.py title SCRIPT [--version V]
       tour_text.py description SCRIPT [--version V]
  SCRIPT     the tour's script
  --version  the release the video shows, such as v0.1.0; left out, the texts name none
Prints the text to standard output. Exits 1 with a message when the script is not one, when
its chapters would not show as a chapter list, or when a text breaks the platform's limits.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

# What a video platform accepts: YouTube shows a chapter list only when it starts at 0:00, has
# at least three chapters and none shorter than ten seconds, and it refuses angle brackets and
# texts over these lengths.
FEWEST_CHAPTERS = 3
SHORTEST_CHAPTER_SECONDS = 10
TITLE_LIMIT = 100
DESCRIPTION_LIMIT = 5000

REPOSITORY = "https://github.com/SMB-M87/Kinetra-Lab"
ENGINE_REPOSITORY = "https://github.com/SMB-M87/Kinetra"
PROGRAMMERS_MARK = " (for programmers)"

INTRODUCTION = (
    "A full tour of Kinetra-Lab{version}: three small worlds built on one engine, Kinetra. A crowd "
    "demo, a survival game and a factory simulation, the tools that let you look inside them while "
    "they run, and how the project is made.\n\n"
    "Every part starts in plain language. The chapters marked \"for programmers\" name the "
    "algorithms, the choices and the measurements, and can be skipped."
)
MAKING = (
    "The code is written by an AI coding agent, directed by one person. Every change starts as an "
    "issue; a change with a design choice gets a written plan in a pull request before the code; "
    "tests come with the change, the agent reviews its own work, and the checks build and test it "
    "on Linux and Windows. After the merge the plan becomes a page in the wiki.\n"
    "This video is made the same way: a script plays the applications with a fixed seed and the "
    "frames are rendered from the code, so the tour can be made again whenever they change. The "
    "voice is generated, with the open Kokoro model."
)


class ScriptError(Exception):
    """The script is not usable; the message says why."""


def load_script(path: Path) -> dict:
    """The tour's script from `path`, checked for the fields the texts and the voice need."""
    try:
        script = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        raise ScriptError(f"cannot read the tour script {path}: {error}") from error
    try:
        rate, frames = script["frames_per_second"], script["frames"]
        if not (isinstance(rate, int) and rate > 0 and isinstance(frames, int) and frames > 0):
            raise ScriptError(f"{path}: frames_per_second and frames must be positive whole numbers")
        for chapter in script["chapters"]:
            if not chapter["title"] or chapter["audience"] not in ("everyone", "programmers"):
                raise ScriptError(f"{path}: a chapter has no title or an unknown audience")
            float(chapter["seconds"]), str(chapter["summary"])
        for line in script["lines"]:
            if not line["text"] or float(line["slot_seconds"]) <= 0:
                raise ScriptError(f"{path}: a spoken line has no text or no time")
            float(line["seconds"])
    except (KeyError, TypeError, ValueError) as error:
        raise ScriptError(f"{path} is not a tour script: {error!r}") from error
    return script


def duration_seconds(script: dict) -> float:
    return script["frames"] / script["frames_per_second"]


def timestamp(seconds: float) -> str:
    """`seconds` as a chapter time: M:SS, or H:MM:SS from an hour on, rounded down."""
    whole = int(seconds)
    hours, minutes, rest = whole // 3600, whole % 3600 // 60, whole % 60
    return f"{hours}:{minutes:02}:{rest:02}" if hours else f"{minutes}:{rest:02}"


def check_chapters(script: dict) -> None:
    """Raises ScriptError when the chapters would not show as a chapter list."""
    chapters = script["chapters"]
    if len(chapters) < FEWEST_CHAPTERS:
        raise ScriptError(f"a chapter list needs at least {FEWEST_CHAPTERS} chapters, not {len(chapters)}")
    if chapters[0]["seconds"] != 0:
        raise ScriptError(f"the first chapter, \"{chapters[0]['title']}\", does not start at 0:00")
    ends = [chapter["seconds"] for chapter in chapters[1:]] + [duration_seconds(script)]
    for chapter, end in zip(chapters, ends):
        if end - chapter["seconds"] < SHORTEST_CHAPTER_SECONDS:
            raise ScriptError(
                f"chapter \"{chapter['title']}\" is shorter than {SHORTEST_CHAPTER_SECONDS} seconds, "
                "so the chapter list would not show"
            )


def title(version: str | None) -> str:
    name = f"Kinetra-Lab {version}" if version else "Kinetra-Lab"
    text = f"{name}: the full tour (Demo, Dotio, i4sim)"
    if len(text) > TITLE_LIMIT:
        raise ScriptError(f"the title is {len(text)} characters, over the limit of {TITLE_LIMIT}")
    return text


def chapter_title(chapter: dict) -> str:
    return chapter["title"] + (PROGRAMMERS_MARK if chapter["audience"] == "programmers" else "")


def description(script: dict, version: str | None) -> str:
    """The video's description: what it is, the chapter list, a paragraph per chapter, how the
    project is made and the links. Raises ScriptError for chapters that make no list and for a
    text the platform would refuse."""
    check_chapters(script)
    chapters = script["chapters"]
    parts = [
        INTRODUCTION.format(version=f" {version}" if version else ""),
        "CHAPTERS\n" + "\n".join(f"{timestamp(c['seconds'])} {chapter_title(c)}" for c in chapters),
        "WHAT YOU SEE\n" + "\n".join(f"{chapter_title(c)}. {c['summary']}" for c in chapters),
        "HOW IT IS MADE\n" + MAKING,
        "LINKS\n"
        f"Kinetra-Lab: {REPOSITORY}\n"
        f"Kinetra, the engine: {ENGINE_REPOSITORY}\n"
        f"Windows download, unzip and start: {REPOSITORY}/releases\n"
        f"Documentation: {REPOSITORY}/wiki",
    ]
    text = "\n\n".join(parts) + "\n"
    if "<" in text or ">" in text:
        raise ScriptError("the description holds an angle bracket, which the platform refuses")
    if len(text) > DESCRIPTION_LIMIT:
        raise ScriptError(f"the description is {len(text)} characters, over the limit of {DESCRIPTION_LIMIT}")
    return text


def main(arguments: list[str]) -> int:
    parser = argparse.ArgumentParser(description="Title and description of the tour video.")
    parser.add_argument("text", choices=("title", "description"))
    parser.add_argument("script", type=Path)
    parser.add_argument("--version")
    options = parser.parse_args(arguments)
    try:
        script = load_script(options.script)
        text = title(options.version) + "\n" if options.text == "title" else description(script, options.version)
    except ScriptError as error:
        print(f"tour_text: {error}", file=sys.stderr)
        return 1
    sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
