#!/usr/bin/env python3
"""Writes the progress page: what merged in Kinetra-Lab and Kinetra since the last version,
the newest clips of docs/media/, and one line per earlier version, as one static HTML file
with the clips beside it. See tools/progress/README.md.

Usage: tools/progress/build_page.py --out <dir> [--root <Lab checkout>]

The checkout needs its full history and its tags, and the Kinetra submodule its history from
the last version's pointer on. Each pull request's title and description come from GitHub
through `gh api`, so GH_TOKEN (or a logged-in gh) must be able to read both repositories.
"""

from __future__ import annotations

import argparse
import dataclasses
import datetime as dt
import html
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Callable

LAB_REPO = "SMB-M87/Kinetra-Lab"
KINETRA_REPO = "SMB-M87/Kinetra"
SUBMODULE = "external/Kinetra"
CLIP_COUNT = 12
SENTENCES = 3
SUMMARY_CHARACTERS = 420

MERGE_SUBJECT = re.compile(r"^Merge pull request #(\d+) from ")
SQUASH_SUBJECT = re.compile(r"\(#(\d+)\)$")
VERSION_TAG = re.compile(r"^v\d+\.\d+\.\d+$")
# Lab's pointer-only pull requests, opened by Kinetra's lab-pointer workflow: the page shows the
# Kinetra pull requests they bring in instead.
POINTER_BRANCH = re.compile(r" from \S+/chore/kinetra-pointer\S*$")
# Closing references such as "Closes #5", "Part of SMB-M87/Kinetra#1, #2." or the template's bare
# "Closes #": a line of nothing else is dropped, a line with prose behind them keeps the prose.
_REFERENCES = (r"(Closes|Fixes|Resolves|Part of)\s*([\w./-]*#\d*(\s*(,|and)\s*[\w./-]*#\d+)*)?")
REFERENCES_ONLY = re.compile(rf"^{_REFERENCES}\s*[.:;]?\s*$", re.IGNORECASE)
REFERENCES_PREFIX = re.compile(rf"^{_REFERENCES}\s*[.:;]\s*(?=\S)", re.IGNORECASE)
EMPHASIS = re.compile(r"(\*\*|\*|(?<!\w)__|(?<!\w)_)(?=\S)(.+?)(?<=\S)\1(?!\w)")


@dataclasses.dataclass(frozen=True)
class Merge:
    """One pull request merged into a repository's main, as its first-parent history shows it."""

    repo: str
    number: int
    merged_at: str


@dataclasses.dataclass(frozen=True)
class Card:
    """What the page shows of one merged pull request."""

    repo: str
    number: int
    title: str
    summary: str
    url: str
    merged_at: str


@dataclasses.dataclass(frozen=True)
class Clip:
    """A GIF of a docs/media/ folder, with when a commit last changed it."""

    path: Path
    changed_at: str
    new: bool

    @property
    def name(self) -> str:
        """Its file name on the page; Kinetra's clips start with kinetra-, so names never clash."""
        return ("kinetra-" if self.path.parts[0] == "external" else "") + self.path.name


@dataclasses.dataclass(frozen=True)
class Version:
    """An earlier version: its tag, the date of its commit and how many pull requests it took in."""

    tag: str
    date: str
    merges: int


def git(repo: Path, *args: str) -> str:
    # core.quotePath=false: a file name with non-ASCII letters comes out as it is, not quoted.
    return subprocess.run(["git", "-C", str(repo), "-c", "core.quotePath=false", *args],
                          check=True, capture_output=True, text=True).stdout


def instant(stamp: str) -> dt.datetime:
    """An ISO 8601 time as an aware datetime, so that times with different UTC offsets compare
    by the moment they name, not as text."""
    try:
        when = dt.datetime.fromisoformat(stamp.replace("Z", "+00:00"))
    except ValueError:
        return dt.datetime.min.replace(tzinfo=dt.timezone.utc)
    return when if when.tzinfo else when.replace(tzinfo=dt.timezone.utc)


def versions(root: Path) -> list[str]:
    """The version tags that HEAD contains, newest first."""
    tags = git(root, "tag", "--merged", "HEAD", "--sort=-v:refname", "--list", "v*").split()
    return [tag for tag in tags if VERSION_TAG.match(tag)]


def merges(repo: Path, name: str, base: str | None, head: str = "HEAD") -> list[Merge]:
    """The pull requests merged into `repo` from `base` (excluded) to `head`, newest first."""
    span = f"{base}..{head}" if base else head
    found = []
    for line in git(repo, "log", "--first-parent", "--format=%cI%x09%s", span).splitlines():
        date, _, subject = line.partition("\t")
        match = MERGE_SUBJECT.match(subject) or SQUASH_SUBJECT.search(subject)
        if match and not POINTER_BRANCH.search(subject):
            found.append(Merge(name, int(match.group(1)), date))
    return found


def kinetra_pointer(root: Path, revision: str) -> str | None:
    """The Kinetra commit that Lab's `revision` points at, or None before the submodule."""
    try:
        return git(root, "rev-parse", f"{revision}:{SUBMODULE}").strip()
    except subprocess.CalledProcessError:
        return None


def all_merges(root: Path, base: str | None, head: str = "HEAD") -> list[Merge]:
    """Lab's merges and Kinetra's merges over the range Lab's pointer moved, newest first."""
    found = merges(root, LAB_REPO, base, head)
    new = kinetra_pointer(root, head)
    old = kinetra_pointer(root, base) if base else None
    if new and new != old:
        found += merges(root / SUBMODULE, KINETRA_REPO, old, new)
    return sorted(found, key=lambda merge: instant(merge.merged_at), reverse=True)


def section(body: str, heading: str) -> str | None:
    """The text under `## <heading>` up to the next level-two heading, or None."""
    match = re.search(rf"^##\s+{re.escape(heading)}\s*$(.*?)(?=^##\s|\Z)", body,
                      re.MULTILINE | re.DOTALL | re.IGNORECASE)
    return match.group(1) if match else None


def plain(markdown: str) -> list[str]:
    """The paragraphs of `markdown` as plain text: no comments, code, tables, headings,
    images, list markers, emphasis, or link targets; and no closing lines such as Closes #1."""
    text = re.sub(r"<!--.*?-->", "", markdown, flags=re.DOTALL)
    text = re.sub(r"^```.*?^```", "", text, flags=re.MULTILINE | re.DOTALL)
    paragraphs, lines = [], []
    for line in text.splitlines() + [""]:
        stripped = line.strip()
        skip = (stripped.startswith(("|", "#", ">"))
                or REFERENCES_ONLY.match(stripped)
                or re.match(r"^(Effort|Sessions):", stripped))
        if not stripped or skip:
            if lines:
                paragraphs.append(" ".join(lines))
                lines = []
            continue
        prose = REFERENCES_PREFIX.sub("", stripped)
        if prose != stripped:
            stripped = prose[:1].upper() + prose[1:]
        lines.append(re.sub(r"^([-*+]|\d+\.)\s+", "", stripped))
    cleaned = []
    for paragraph in paragraphs:
        paragraph = re.sub(r"!\[[^\]]*\]\([^)]*\)", "", paragraph)
        paragraph = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", paragraph)
        paragraph = re.sub(r"<[^>]+>", "", paragraph)
        # Emphasis only outside code spans, so that snake_case names keep their underscores.
        parts = re.split(r"`([^`]*)`", paragraph)
        paragraph = "".join(part if index % 2 else EMPHASIS.sub(r"\2", part)
                            for index, part in enumerate(parts))
        paragraph = re.sub(r"\s+", " ", paragraph).strip()
        if paragraph:
            cleaned.append(paragraph)
    return cleaned


def summary(body: str | None) -> str:
    """Two or three sentences on what and why: from the description's What and why, else from
    its first paragraphs; at most SENTENCES sentences and about SUMMARY_CHARACTERS characters."""
    body = body or ""
    paragraphs = plain(section(body, "What and why") or "") or plain(section(body, "Summary") or "")
    if not paragraphs:
        paragraphs = plain(body)
    sentences = re.split(r"(?<=[.!?])\s+(?=[A-Z0-9(\"'])", " ".join(paragraphs))
    chosen = []
    for sentence in sentences:
        if chosen and (len(chosen) == SENTENCES
                       or len(" ".join(chosen + [sentence])) > SUMMARY_CHARACTERS):
            break
        chosen.append(sentence)
    text = " ".join(chosen)
    if len(text) > SUMMARY_CHARACTERS:
        text = text[:SUMMARY_CHARACTERS].rsplit(" ", 1)[0] + " …"
    return text


Fetch = Callable[[str, int], dict]


def gh_pull(repo: str, number: int) -> dict:
    """A pull request from GitHub through gh api."""
    out = subprocess.run(["gh", "api", f"repos/{repo}/pulls/{number}"], check=True,
                         capture_output=True, text=True).stdout
    return json.loads(out)


def cards(found: list[Merge], fetch: Fetch) -> list[Card]:
    made = []
    for merge in found:
        try:
            pull = fetch(merge.repo, merge.number)
        except (subprocess.CalledProcessError, OSError, ValueError) as error:
            # One unreadable pull request costs its text, not the page.
            print(f"::warning title=Pull request not read::{merge.repo}#{merge.number}: {error}",
                  file=sys.stderr)
            pull = {}
        made.append(Card(merge.repo, merge.number, pull.get("title") or f"#{merge.number}",
                         summary(pull.get("body")),
                         pull.get("html_url") or f"https://github.com/{merge.repo}/pull/{merge.number}",
                         pull.get("merged_at") or merge.merged_at))
    return made


def clips(repo: Path, prefix: str, since: str | None, count: int = CLIP_COUNT) -> list[Clip]:
    """The GIFs of `repo`'s docs/media/ that still exist, by the last commit that changed them,
    newest first; `new` when that commit came after `since`."""
    seen, found = set(), []
    log = git(repo, "log", "--format=@%cI", "--name-only", "--diff-filter=AMR", "HEAD", "--",
              "docs/media/*.gif")
    date = ""
    for line in log.splitlines():
        if line.startswith("@"):
            date = line[1:]
        elif line and line not in seen:
            seen.add(line)
            if (repo / line).is_file():
                found.append((date, line))
    newer = set()
    if since:
        newer = set(git(repo, "log", "--format=", "--name-only", f"{since}..HEAD", "--",
                        "docs/media/*.gif").splitlines())
    found.sort(key=lambda item: instant(item[0]), reverse=True)
    return [Clip(Path(prefix) / path if prefix else Path(path), date, path in newer)
            for date, path in found[:count]]


def all_clips(root: Path, since: str | None) -> list[Clip]:
    found = clips(root, "", since)
    kinetra = root / SUBMODULE
    if (kinetra / ".git").exists():
        old = kinetra_pointer(root, since) if since else None
        found += clips(kinetra, SUBMODULE, old)
    found.sort(key=lambda clip: instant(clip.changed_at), reverse=True)
    return found[:CLIP_COUNT]


def earlier_versions(root: Path, tags: list[str]) -> list[Version]:
    """One entry per version tag, each with the merges since the tag before it."""
    made = []
    for index, tag in enumerate(tags):
        before = tags[index + 1] if index + 1 < len(tags) else None
        date = git(root, "log", "-1", "--format=%cs", tag).strip()
        made.append(Version(tag, date, len(all_merges(root, before, tag))))
    return made


def day(stamp: str) -> str:
    """`2026-12-11T21:37:00Z` as `11 Dec 2026`."""
    try:
        when = dt.datetime.fromisoformat(stamp.replace("Z", "+00:00"))
    except ValueError:
        return stamp
    return f"{when.day} {when:%b %Y}"


STYLE = """
:root { color-scheme: light dark; --accent: #264c66; --link: #264c66; --text: #1b1f24;
  --dim: #57606a; --bg: #f6f8fa; --card: #ffffff; --line: #d0d7de; }
@media (prefers-color-scheme: dark) {
  :root { --link: #8fb8d4; --text: #d8dee4; --dim: #9aa4ae; --bg: #090b12; --card: #0f1a29;
    --line: #22303f; } }
* { box-sizing: border-box; }
body { margin: 0; background: var(--bg); color: var(--text);
  font: 16px/1.5 system-ui, -apple-system, "Segoe UI", sans-serif; }
main { max-width: 760px; margin: 0 auto; padding: 24px 16px 48px; }
header { border-bottom: 4px solid var(--accent); padding-bottom: 12px; margin-bottom: 24px; }
h1 { margin: 0 0 4px; font-size: 1.6rem; }
h2 { font-size: 1.2rem; margin: 32px 0 12px; }
a { color: var(--link); }
.dim, time { color: var(--dim); font-size: 0.9rem; }
nav a { margin-right: 16px; }
.clips { display: grid; grid-template-columns: repeat(auto-fill, minmax(220px, 1fr)); gap: 12px; }
figure { margin: 0; background: var(--card); border: 1px solid var(--line); border-radius: 6px;
  overflow: hidden; }
figure img { display: block; width: 100%; height: auto; }
figcaption { padding: 4px 8px; font-size: 0.85rem; color: var(--dim); }
.new { color: var(--link); font-weight: 600; }
article { background: var(--card); border: 1px solid var(--line); border-left: 4px solid var(--accent);
  border-radius: 6px; padding: 12px 16px; margin-bottom: 12px; }
article h3 { margin: 0 0 4px; font-size: 1.05rem; }
article p { margin: 4px 0 0; }
.repo { font-size: 0.8rem; font-weight: 600; text-transform: uppercase; letter-spacing: 0.04em;
  color: var(--dim); }
ul.versions { padding-left: 20px; }
"""


def render(title_version: str | None, made: list[Card], shown: list[Clip], earlier: list[Version],
           commit: str, now: dt.datetime, coverage: bool = False, bench: bool = False,
           main: bool = False) -> str:
    e = html.escape
    since = f"since {title_version}" if title_version else "so far"
    out = [
        "<!doctype html>",
        '<html lang="en">',
        "<head>",
        '<meta charset="utf-8">',
        '<meta name="viewport" content="width=device-width, initial-scale=1">',
        "<title>Kinetra-Lab progress</title>",
        '<link rel="icon" href="../icon-192.png">',
        f"<style>{STYLE}</style>",
        "</head>",
        "<body>",
        "<main>",
        "<header>",
        "<h1>Kinetra-Lab progress</h1>",
        f'<p class="dim">What merged in Kinetra-Lab and its engine Kinetra {e(since)}. Updated '
        f'<time datetime="{e(now.isoformat(timespec="minutes"))}">{e(now.strftime("%Y-%m-%d %H:%M"))} UTC</time>'
        f' at <a href="https://github.com/{LAB_REPO}/commit/{e(commit)}">{e(commit[:7])}</a>.</p>',
        '<nav><a href="../">Play in your browser</a>'
        # Only when site.yml put main's newest web build at /main/ (SMB-M87/Kinetra-Lab#1013).
        + ('<a href="../main/">Play the newest merge</a>' if main else "")
        +         f'<a href="https://github.com/{LAB_REPO}/releases">Downloads</a>'
        # Only when site.yml put main's report at /coverage/, so the link is never dead.
        + ('<a href="../coverage/">Test coverage</a>' if coverage else "")
        # Only when site.yml built the experiment history at /bench/.
        + ('<a href="../bench/">Experiment results</a>' if bench else "")
        + f'<a href="https://github.com/{LAB_REPO}">Kinetra-Lab</a>'
        f'<a href="https://github.com/{KINETRA_REPO}">Kinetra</a></nav>',
        "</header>",
    ]
    if shown:
        out.append("<h2>Newest clips</h2>")
        out.append('<div class="clips">')
        for clip in shown:
            name = clip.path.stem.replace("-", " ")
            mark = f' <span class="new">new {e(since)}</span>' if clip.new else ""
            out.append(f'<figure><img src="clips/{e(clip.name)}" alt="{e(name)}" loading="lazy">'
                       f"<figcaption>{e(name)} · {e(day(clip.changed_at))}{mark}</figcaption></figure>")
        out.append("</div>")
    out.append(f"<h2>Merged {e(since)} ({len(made)})</h2>")
    if not made:
        out.append('<p class="dim">Nothing merged yet.</p>')
    for card in made:
        repo = "Kinetra" if card.repo == KINETRA_REPO else "Kinetra-Lab"
        out.append("<article>")
        out.append(f'<div class="repo">{e(repo)} #{card.number}</div>')
        out.append(f'<h3><a href="{e(card.url)}">{e(card.title)}</a></h3>')
        out.append(f'<time datetime="{e(card.merged_at)}">{e(day(card.merged_at))}</time>')
        if card.summary:
            out.append(f"<p>{e(card.summary)}</p>")
        out.append("</article>")
    if earlier:
        out.append("<h2>Earlier versions</h2>")
        out.append('<ul class="versions">')
        for version in earlier:
            url = f"https://github.com/{LAB_REPO}/releases/tag/{version.tag}"
            out.append(f'<li><a href="{e(url)}">{e(version.tag)}</a> · {e(version.date)} · '
                       f"{version.merges} pull requests</li>")
        out.append("</ul>")
    out += ["</main>", "</body>", "</html>", ""]
    return "\n".join(out)


def build(root: Path, out: Path, fetch: Fetch = gh_pull, now: dt.datetime | None = None,
          coverage: bool = False, bench: bool = False, main: bool = False) -> Path:
    """Writes index.html and clips/ into `out` (both replaced) and returns the page's path.
    `coverage` links the coverage report, which the site then has at /coverage/, and `bench`
    the experiment history at /bench/, `main` the web build of main's newest merge at /main/."""
    tags = versions(root)
    last = tags[0] if tags else None
    made = cards(all_merges(root, last), fetch)
    shown = all_clips(root, last)
    earlier = earlier_versions(root, tags)
    commit = git(root, "rev-parse", "HEAD").strip()
    now = now or dt.datetime.now(dt.timezone.utc)
    # Only what this script writes is replaced, so a mistyped --out loses nothing else.
    shutil.rmtree(out / "clips", ignore_errors=True)
    (out / "clips").mkdir(parents=True)
    for clip in shown:
        shutil.copyfile(root / clip.path, out / "clips" / clip.name)
    page = out / "index.html"
    page.write_text(render(last, made, shown, earlier, commit, now, coverage, bench, main), encoding="utf-8")
    return page


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=Path, required=True, help="the folder of the page")
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2],
                        help="the Lab checkout (default: this one)")
    parser.add_argument("--coverage", action="store_true",
                        help="link the coverage report that the site has at /coverage/")
    parser.add_argument("--bench", action="store_true",
                        help="link the experiment history that the site has at /bench/")
    parser.add_argument("--main", action="store_true",
                        help="link the web build of main's newest merge that the site has at /main/")
    args = parser.parse_args(argv)
    page = build(args.root.resolve(), args.out, coverage=args.coverage, bench=args.bench,
                 main=args.main)
    print(page)
    return 0


if __name__ == "__main__":
    sys.exit(main())
