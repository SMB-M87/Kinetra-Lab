"""The text of a version's draft release "Video vX.Y.Z", which holds the version's video and
shorts, out of the public's sight. Two workflows write it: video.yml the video's section and
shorts.yml the shorts' section; each replaces its own section and keeps the other.

A section is wrapped in markers that name the commit it was rendered from:

    <!-- video 0123abcd... -->
    ...
    <!-- /video -->

A draft written before the video's section got its name calls it "tour"; it is read as the video.

Usage:
  video_draft.py title VERSION              the draft's title: "Video v0.2.0", or "Video preview"
  video_draft.py tag VERSION                its tag name (never created): video-v0.2.0
  video_draft.py splice VERSION SECTION COMMIT FILE < BODY
                                            the body with SECTION replaced by FILE's text
  video_draft.py commit SECTION < BODY      the commit SECTION names, or nothing

VERSION may be empty, for a render without a version.
"""
from __future__ import annotations

import re
import sys

SECTIONS = ("video", "shorts")
OLD_NAMES = {"video": "tour"}


def title(version: str) -> str:
    return f"Video {version or 'preview'}"


def tag(version: str) -> str:
    return f"video-{version or 'preview'}"


def head(version: str) -> str:
    what = f"Kinetra-Lab {version}" if version else "a render without a version"
    return (f"**Draft: only people with push access see it. Do not publish.** The videos of {what}: the video and "
            "the shorts, to download, on a phone too, and to post by hand. The public release holds the zip and "
            "the text.")


def sections(body: str) -> dict[str, tuple[str, str]]:
    found = {}
    for name in SECTIONS:
        for written in (name, OLD_NAMES.get(name)):
            m = re.search(rf"<!-- {written} ([0-9a-f]*) -->\n(.*?)\n<!-- /{written} -->", body, re.S)
            if m:
                found[name] = (m[1], m[2])
                break
    return found


def splice(body: str, version: str, name: str, commit: str, text: str) -> str:
    if name not in SECTIONS:
        raise SystemExit(f"video_draft: no section {name!r}; there are {', '.join(SECTIONS)}")
    found = sections(body)
    found[name] = (commit, text.strip("\n"))
    parts = [head(version)]
    for s in SECTIONS:
        if s in found:
            c, t = found[s]
            parts.append(f"<!-- {s} {c} -->\n{t}\n<!-- /{s} -->")
    return "\n\n".join(parts) + "\n"


def main() -> None:
    command, *args = sys.argv[1:] or [""]
    if command == "title" and len(args) == 1:
        print(title(args[0]))
    elif command == "tag" and len(args) == 1:
        print(tag(args[0]))
    elif command == "splice" and len(args) == 4:
        version, name, commit, path = args
        with open(path) as f:
            sys.stdout.write(splice(sys.stdin.read(), version, name, commit, f.read()))
    elif command == "commit" and len(args) == 1:
        print(sections(sys.stdin.read()).get(args[0], ("", ""))[0])
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main()
