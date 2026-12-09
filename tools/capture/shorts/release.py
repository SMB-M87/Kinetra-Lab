"""Writes the shorts' section of the version's draft release "Video vX.Y.Z": the posting
schedule and, per short, every text to post, each in a code block of its own so that a phone
copies it with one tap.

Usage: release.py OUTPUT.md   (KINETRA_SHORTS_VERSION names the version)
"""
import sys
from pathlib import Path

import shorts_version
from catalog import SCHEDULE, SHORTS, check_texts, short, youtube_description

SCRIPTS = shorts_version.FOLDER


def block(text: str) -> str:
    return f"```text\n{text}\n```"


def main() -> None:
    check_texts()
    out = ["## Shorts", "",
           "Each short is one MP4 for both X and YouTube Shorts (1080 × 1920, 30 fps, H.264, AAC, -14 LUFS), "
           "with its cover. The captions are burned into the picture, for X and YouTube alike: there is no "
           "`.srt` to upload, which would show them twice.", "",
           "### Posting schedule", "",
           "Times are Dutch time (CET). Week 1, one or two a day: the strangest proof first, game AI on day two "
           "for the developers who star repositories, the surprising result at an evening peak mid-week, "
           "time-lapses at the weekend, and the documentary last, when people have time. Weeks 2 and 3, two a "
           "day at lunch and in the evening (11:00 and 17:00 on holidays and weekends): the robot conflicts "
           "first, since 07 drew the most views of week 1, then the two series by turns, *I deleted one rule* "
           "(i4sim) and *Guess which one is my old code* (Demo), each showcase's explainer close by.", "",
           "| Day | Time | Short | Why then |", "| --- | --- | --- | --- |"]
    for day, time, n, why in SCHEDULE:
        s = short(n)
        ready = (SCRIPTS / f"short{n}.py").exists()
        out.append(f"| {day} | {time} | {n} {s['title']}{'' if ready else ' (not rendered yet)'} | {why} |")
    for s in SHORTS:
        n = s["n"]
        stem = f"{n}-{s['slug']}"
        ready = (SCRIPTS / f"short{n}.py").exists()
        out += ["", f"### {n} · {s['title']}", "",
                f"Files: `{stem}.mp4`, `{stem}-cover.png`" if ready else
                "Not rendered yet: the hook and these texts wait for approval.", "",
                "**YouTube title**", block(s["title"]), "**YouTube description**", block(youtube_description(s)),
                "**X post**", block(s["x_post"]), "**X reply**", block(s["x_reply"]), "**Alt text**", block(s["alt"])]
    Path(sys.argv[1]).write_text("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
