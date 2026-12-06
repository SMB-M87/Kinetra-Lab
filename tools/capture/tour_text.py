#!/usr/bin/env python3
"""Writes the title and the description of the tour video from the tour's transcript.

The transcript is the JSON that `kinetra_capture --tour ... --transcript FILE` writes: the
video's chapters and spoken lines with the times of the picture. The description's chapter list
uses those times, so it cannot drift from the video. See tools/capture/README.md#the-tour-video.

Usage: tour_text.py title TRANSCRIPT [--version V]
       tour_text.py description TRANSCRIPT [--version V]
  TRANSCRIPT  the tour's transcript
  --version   the release the video shows, such as v0.1.0; left out, the texts name none
Prints the text to standard output. Exits 1 with a message when the file is no transcript, when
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
    "A full tour of Kinetra-Lab{version}: four small worlds built on one engine, Kinetra. A crowd "
    "demo, a survival game, a factory simulation and a lab in which creatures learn and evolve, the "
    "tools that let you look inside them while they run, and how the project is made.\n\n"
    "Every part starts in plain language. The chapters marked \"for programmers\" name the "
    "algorithms, the choices and the measurements, and can be skipped."
)
# How the project is made is a chapter of the tour, with its own paragraph; this says how the
# video is, and that its voice is not a person's.
MAKING = (
    "A script plays the applications with a fixed seed, so the tour can be made again whenever they "
    "change. The voice is generated, with the open Kokoro model."
)


class TranscriptError(Exception):
    """The transcript is not usable; the message says why."""


def load_transcript(path: Path) -> dict:
    """The tour's transcript from `path`, checked for the fields the texts and the voice need."""
    try:
        transcript = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        raise TranscriptError(f"cannot read the tour transcript {path}: {error}") from error
    try:
        rate, frames = transcript["frames_per_second"], transcript["frames"]
        if not (isinstance(rate, int) and rate > 0 and isinstance(frames, int) and frames > 0):
            raise TranscriptError(f"{path}: frames_per_second and frames must be positive whole numbers")
        for chapter in transcript["chapters"]:
            if not chapter["title"] or chapter["audience"] not in ("everyone", "programmers"):
                raise TranscriptError(f"{path}: a chapter has no title or an unknown audience")
            float(chapter["seconds"]), str(chapter["summary"])
        for line in transcript["lines"]:
            if not line["text"] or float(line["slot_seconds"]) <= 0:
                raise TranscriptError(f"{path}: a spoken line has no text or no time")
            float(line["seconds"])
    except (KeyError, TypeError, ValueError) as error:
        raise TranscriptError(f"{path} is not a tour transcript: {error!r}") from error
    return transcript


def duration_seconds(transcript: dict) -> float:
    return transcript["frames"] / transcript["frames_per_second"]


def timestamp(seconds: float) -> str:
    """`seconds` as a chapter time: M:SS, or H:MM:SS from an hour on, rounded down."""
    whole = int(seconds)
    hours, minutes, rest = whole // 3600, whole % 3600 // 60, whole % 60
    return f"{hours}:{minutes:02}:{rest:02}" if hours else f"{minutes}:{rest:02}"


def check_chapters(transcript: dict) -> None:
    """Raises TranscriptError when the chapters would not show as a chapter list."""
    chapters = transcript["chapters"]
    if len(chapters) < FEWEST_CHAPTERS:
        raise TranscriptError(f"a chapter list needs at least {FEWEST_CHAPTERS} chapters, not {len(chapters)}")
    if chapters[0]["seconds"] != 0:
        raise TranscriptError(f"the first chapter, \"{chapters[0]['title']}\", does not start at 0:00")
    ends = [chapter["seconds"] for chapter in chapters[1:]] + [duration_seconds(transcript)]
    for chapter, end in zip(chapters, ends):
        if end - chapter["seconds"] < SHORTEST_CHAPTER_SECONDS:
            raise TranscriptError(
                f"chapter \"{chapter['title']}\" is shorter than {SHORTEST_CHAPTER_SECONDS} seconds, "
                "so the chapter list would not show"
            )


def title(version: str | None) -> str:
    name = f"Kinetra-Lab {version}" if version else "Kinetra-Lab"
    text = f"{name}: the full tour (Demo, Dotio, i4sim, Evo)"
    if len(text) > TITLE_LIMIT:
        raise TranscriptError(f"the title is {len(text)} characters, over the limit of {TITLE_LIMIT}")
    return text


def chapter_title(chapter: dict) -> str:
    return chapter["title"] + (PROGRAMMERS_MARK if chapter["audience"] == "programmers" else "")


def description(transcript: dict, version: str | None) -> str:
    """The video's description: what it is, the chapter list, a paragraph per chapter, how the
    project is made and the links. Raises TranscriptError for chapters that make no list and for a
    text the platform would refuse."""
    check_chapters(transcript)
    chapters = transcript["chapters"]
    parts = [
        INTRODUCTION.format(version=f" {version}" if version else ""),
        "CHAPTERS\n" + "\n".join(f"{timestamp(c['seconds'])} {chapter_title(c)}" for c in chapters),
        # The list above marks the chapters for programmers; here the summary says what they name.
        "WHAT YOU SEE\n" + "\n".join(f"{c['title']}. {c['summary']}" for c in chapters),
        "HOW THIS VIDEO IS MADE\n" + MAKING,
        "LINKS\n"
        f"Kinetra-Lab: {REPOSITORY}\n"
        f"Kinetra, the engine: {ENGINE_REPOSITORY}\n"
        f"Windows download, unzip and start: {REPOSITORY}/releases\n"
        f"Documentation: {REPOSITORY}/wiki",
    ]
    text = "\n\n".join(parts) + "\n"
    if "<" in text or ">" in text:
        raise TranscriptError("the description holds an angle bracket, which the platform refuses")
    if len(text) > DESCRIPTION_LIMIT:
        raise TranscriptError(f"the description is {len(text)} characters, over the limit of {DESCRIPTION_LIMIT}")
    return text


def main(arguments: list[str]) -> int:
    parser = argparse.ArgumentParser(description="Title and description of the tour video.")
    parser.add_argument("text", choices=("title", "description"))
    parser.add_argument("transcript", type=Path)
    parser.add_argument("--version")
    options = parser.parse_args(arguments)
    try:
        transcript = load_transcript(options.transcript)
        if options.version == "v0.2.0" and transcript.get("version") == options.version and "youtube" in transcript:
            check_chapters(transcript)
            text = transcript["youtube"][options.text].rstrip() + "\n"
        else:
            text = title(options.version) + "\n" if options.text == "title" else description(transcript, options.version)
    except TranscriptError as error:
        print(f"tour_text: {error}", file=sys.stderr)
        return 1
    sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
