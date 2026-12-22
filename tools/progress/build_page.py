#!/usr/bin/env python3
"""Writes the progress page: what merged in Kinetra-Lab and Kinetra since the last version,
the version in the making, the videos of the README, the newest clips of docs/media/, and one
line per earlier version, as one static HTML file with the pictures beside it. See https://github.com/SMB-M87/Kinetra-Lab/wiki/Tools-progress.

Usage: tools/progress/build_page.py --out <dir> [--root <Lab checkout>]

The checkout needs its full history and its tags, and the Kinetra submodule its history from
the last version's pointer on. Each pull request's title and description come from GitHub
through `gh api`, as do the milestones and the issues that are being worked on, so GH_TOKEN (or a logged-in gh) must be able to read both repositories.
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
POINTER_BRANCH = re.compile(r" from \S+/chore/kinetra-pointer\S*$")
_REFERENCES = (r"(Closes|Fixes|Resolves|Part of)\s*([\w./-]*#\d*(\s*(,|and)\s*[\w./-]*#\d+)*)?")
REFERENCES_ONLY = re.compile(rf"^{_REFERENCES}\s*[.:;]?\s*$", re.IGNORECASE)
REFERENCES_PREFIX = re.compile(rf"^{_REFERENCES}\s*[.:;]\s*(?=\S)", re.IGNORECASE)
SPRINT_LOG = re.compile(r"\bsprint log$", re.IGNORECASE)
VIDEO = re.compile(r"\[!\[([^\]]*)\]\((docs/media/[\w.-]+\.(?:png|jpg))\)\]"
                   r"\((https://youtu\.be/[\w-]+)\)")
EMPHASIS = re.compile(r"(\*\*|\*|(?<!\w)__|(?<!\w)_)(?=\S)(.+?)(?<=\S)\1(?!\w)")


@dataclasses.dataclass(frozen=True)
class Merge:
    repo: str
    number: int
    merged_at: str


@dataclasses.dataclass(frozen=True)
class Card:
    repo: str
    number: int
    title: str
    summary: str
    url: str
    merged_at: str


@dataclasses.dataclass(frozen=True)
class Clip:
    path: Path
    changed_at: str
    new: bool

    @property
    def name(self) -> str:
        return ("kinetra-" if self.path.parts[0] == "external" else "") + self.path.name


@dataclasses.dataclass(frozen=True)
class Version:
    tag: str
    date: str
    merges: int


@dataclasses.dataclass(frozen=True)
class Video:
    path: Path
    title: str
    url: str


@dataclasses.dataclass(frozen=True)
class Milestone:
    version: str
    theme: str
    url: str
    done: int
    total: int


@dataclasses.dataclass(frozen=True)
class Task:
    title: str
    url: str


@dataclasses.dataclass(frozen=True)
class Plan:
    milestones: list[Milestone]
    tasks: list[Task]


def git(repo: Path, *args: str) -> str:
    return subprocess.run(["git", "-C", str(repo), "-c", "core.quotePath=false", *args],
                          check=True, capture_output=True, text=True).stdout


def instant(stamp: str) -> dt.datetime:
    try:
        when = dt.datetime.fromisoformat(stamp.replace("Z", "+00:00"))
    except ValueError:
        return dt.datetime.min.replace(tzinfo=dt.timezone.utc)
    return when if when.tzinfo else when.replace(tzinfo=dt.timezone.utc)


def versions(root: Path) -> list[str]:
    tags = git(root, "tag", "--merged", "HEAD", "--sort=-v:refname", "--list", "v*").split()
    return [tag for tag in tags if VERSION_TAG.match(tag)]


def merges(repo: Path, name: str, base: str | None, head: str = "HEAD") -> list[Merge]:
    span = f"{base}..{head}" if base else head
    found = []
    for line in git(repo, "log", "--first-parent", "--format=%cI%x09%s", span).splitlines():
        date, _, subject = line.partition("\t")
        match = MERGE_SUBJECT.match(subject) or SQUASH_SUBJECT.search(subject)
        if match and not POINTER_BRANCH.search(subject):
            found.append(Merge(name, int(match.group(1)), date))
    return found


def kinetra_pointer(root: Path, revision: str) -> str | None:
    try:
        return git(root, "rev-parse", f"{revision}:{SUBMODULE}").strip()
    except subprocess.CalledProcessError:
        return None


def all_merges(root: Path, base: str | None, head: str = "HEAD") -> list[Merge]:
    found = merges(root, LAB_REPO, base, head)
    new = kinetra_pointer(root, head)
    old = kinetra_pointer(root, base) if base else None
    if new and new != old:
        found += merges(root / SUBMODULE, KINETRA_REPO, old, new)
    return sorted(found, key=lambda merge: instant(merge.merged_at), reverse=True)


def section(body: str, heading: str) -> str | None:
    match = re.search(rf"^##\s+{re.escape(heading)}\s*$(.*?)(?=^##\s|\Z)", body,
                      re.MULTILINE | re.DOTALL | re.IGNORECASE)
    return match.group(1) if match else None


def plain(markdown: str) -> list[str]:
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
        parts = re.split(r"`([^`]*)`", paragraph)
        paragraph = "".join(part if index % 2 else EMPHASIS.sub(r"\2", part)
                            for index, part in enumerate(parts))
        paragraph = re.sub(r"\s+", " ", paragraph).strip()
        if paragraph:
            cleaned.append(paragraph)
    return cleaned


def summary(body: str | None) -> str:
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
    out = subprocess.run(["gh", "api", f"repos/{repo}/pulls/{number}"], check=True,
                         capture_output=True, text=True).stdout
    return json.loads(out)


Read = Callable[[str], list]


def gh_list(path: str) -> list:
    out = subprocess.run(["gh", "api", path], check=True, capture_output=True, text=True).stdout
    return json.loads(out)


def version_key(title: str) -> tuple[int, ...]:
    return tuple(int(part) for part in title[1:].split("."))


def first_sentence(text: str | None) -> str:
    paragraphs = plain(text or "")
    return re.split(r"(?<=[.!?])\s", paragraphs[0], maxsplit=1)[0] if paragraphs else ""


def plan(read: Read, last: str | None) -> Plan:
    def listed(path: str) -> list:
        try:
            return read(path)
        except (subprocess.CalledProcessError, OSError, ValueError) as error:
            print(f"::warning title=Plan not read::{path}: {error}", file=sys.stderr)
            return []

    ahead: dict[str, Milestone] = {}
    tasks = []
    for repo in (LAB_REPO, KINETRA_REPO):
        for found in listed(f"repos/{repo}/milestones?state=open&per_page=100"):
            title = found["title"]
            if not VERSION_TAG.match(title) or (last and version_key(title) <= version_key(last)):
                continue
            done, total = found["closed_issues"], found["closed_issues"] + found["open_issues"]
            if title in ahead:
                known = ahead[title]
                ahead[title] = dataclasses.replace(known, done=known.done + done,
                                                   total=known.total + total)
            elif repo == LAB_REPO:
                ahead[title] = Milestone(title, first_sentence(found.get("description")),
                                         found["html_url"], done, total)
        for issue in listed(f"repos/{repo}/issues?labels=now&state=open&per_page=100"):
            steps = (issue.get("sub_issues_summary") or {}).get("total", 0)
            if "pull_request" not in issue and not steps and not SPRINT_LOG.search(issue["title"]):
                tasks.append(Task(issue["title"], issue["html_url"]))
    return Plan(sorted(ahead.values(), key=lambda one: version_key(one.version)), tasks)


def videos(root: Path) -> list[Video]:
    readme = root / "README.md"
    text = readme.read_text(encoding="utf-8") if readme.is_file() else ""
    found = [Video(Path(path), title, url) for title, path, url in VIDEO.findall(text)
             if (root / path).is_file()]
    return found[::-1]


def cards(found: list[Merge], fetch: Fetch) -> list[Card]:
    made = []
    for merge in found:
        try:
            pull = fetch(merge.repo, merge.number)
        except (subprocess.CalledProcessError, OSError, ValueError) as error:
            print(f"::warning title=Pull request not read::{merge.repo}#{merge.number}: {error}",
                  file=sys.stderr)
            pull = {}
        made.append(Card(merge.repo, merge.number, pull.get("title") or f"#{merge.number}",
                         summary(pull.get("body")),
                         pull.get("html_url") or f"https://github.com/{merge.repo}/pull/{merge.number}",
                         pull.get("merged_at") or merge.merged_at))
    return made


def clips(repo: Path, prefix: str, since: str | None, count: int = CLIP_COUNT) -> list[Clip]:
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
    made = []
    for index, tag in enumerate(tags):
        before = tags[index + 1] if index + 1 < len(tags) else None
        date = git(root, "log", "-1", "--format=%cs", tag).strip()
        made.append(Version(tag, date, len(all_merges(root, before, tag))))
    return made


def day(stamp: str) -> str:
    try:
        when = dt.datetime.fromisoformat(stamp.replace("Z", "+00:00"))
    except ValueError:
        return stamp
    if when.tzinfo:
        when = when.astimezone(dt.timezone.utc)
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
nav a { display: inline-block; margin-right: 16px; }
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
ul { margin: 0; padding-left: 20px; }
.making { background: var(--card); border: 1px solid var(--line); border-radius: 6px;
  padding: 12px 16px; }
.making h2 { margin: 0 0 4px; }
.making h3 { font-size: 1rem; margin: 16px 0 4px; }
.making p { margin: 4px 0; }
.meter { height: 10px; border-radius: 5px; background: var(--line); overflow: hidden; margin: 12px 0 4px; }
.meter span { display: block; height: 100%; background: var(--link); }
details { border-top: 1px solid var(--line); padding: 8px 0; }
summary { cursor: pointer; font-weight: 600; padding: 4px 0; }
details[open] > summary { margin-bottom: 8px; }
"""


def render_plan(planned: Plan) -> list[str]:
    e = html.escape
    if not planned.milestones and not planned.tasks:
        return []
    out = ['<section class="making">']
    if planned.milestones:
        making = planned.milestones[0]
        out.append(f'<h2>In the making: <a href="{e(making.url)}">{e(making.version)}</a></h2>')
        if making.theme:
            out.append(f"<p>{e(making.theme)}</p>")
        if making.total:
            share = 100 * making.done // making.total
            out.append(f'<div class="meter" aria-hidden="true"><span style="width: {share}%"></span></div>')
            out.append(f'<p class="dim">{making.done} of {making.total} issues done</p>')
    if planned.tasks:
        out.append("<h3>Being worked on now</h3>")
        out.append("<ul>")
        out += [f'<li><a href="{e(task.url)}">{e(task.title)}</a></li>' for task in planned.tasks]
        out.append("</ul>")
    if planned.milestones[1:]:
        out.append("<h3>After it</h3>")
        for later in planned.milestones[1:]:
            theme = f" · {e(later.theme)}" if later.theme else ""
            out.append(f'<p><a href="{e(later.url)}">{e(later.version)}</a>{theme}</p>')
    out.append("</section>")
    return out


def render(title_version: str | None, made: list[Card], shown: list[Clip], earlier: list[Version],
           commit: str, now: dt.datetime, coverage: bool = False, bench: bool = False,
           planned: Plan = Plan([], []), films: list[Video] | None = None) -> str:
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
        f'<p class="dim"><a href="#merged">{len(made)} merged</a> in Kinetra-Lab and its engine '
        f'Kinetra {e(since)}. Updated '
        f'<time datetime="{e(now.isoformat(timespec="minutes"))}">{e(now.strftime("%Y-%m-%d %H:%M"))} UTC</time>'
        f' at <a href="https://github.com/{LAB_REPO}/commit/{e(commit)}">{e(commit[:7])}</a>.</p>',
        '<nav><a href="../">Play in your browser</a>'
        f'<a href="https://github.com/{LAB_REPO}/releases">Downloads</a>'
        + ('<a href="../coverage/">Test coverage</a>' if coverage else "")
        + ('<a href="../bench/">Experiment results</a>' if bench else "")
        + f'<a href="https://github.com/{LAB_REPO}">Kinetra-Lab</a>'
        f'<a href="https://github.com/{KINETRA_REPO}">Kinetra</a></nav>',
        "</header>",
    ]
    out += render_plan(planned)
    if films:
        out.append("<h2>Videos</h2>")
        out.append('<div class="clips">')
        for film in films:
            out.append(f'<figure><a href="{e(film.url)}"><img src="videos/{e(film.path.name)}" alt=""'
                       f' loading="lazy"><figcaption>{e(film.title)}</figcaption></a></figure>')
        out.append("</div>")
    if shown:
        out.append("<h2>Newest clips</h2>")
        out.append('<div class="clips">')
        for clip in shown:
            name = clip.path.stem.replace("-", " ")
            mark = f' <span class="new">new {e(since)}</span>' if clip.new else ""
            out.append(f'<figure><img src="clips/{e(clip.name)}" alt="{e(name)}" loading="lazy">'
                       f"<figcaption>{e(name)} · {e(day(clip.changed_at))}{mark}</figcaption></figure>")
        out.append("</div>")
    out.append(f'<h2 id="merged">Merged {e(since)} ({len(made)})</h2>')
    if not made:
        out.append('<p class="dim">Nothing merged yet.</p>')
    days: dict[str, list[Card]] = {}
    for card in made:
        days.setdefault(day(card.merged_at), []).append(card)
    for index, (date, merged) in enumerate(days.items()):
        count = f"{len(merged)} change" + ("" if len(merged) == 1 else "s")
        out.append(f"<details{'' if index else ' open'}><summary>{e(date)} · {count}</summary>")
        for card in merged:
            repo = "Kinetra" if card.repo == KINETRA_REPO else "Kinetra-Lab"
            out.append("<article>")
            out.append(f'<div class="repo">{e(repo)} #{card.number}</div>')
            out.append(f'<h3><a href="{e(card.url)}">{e(card.title)}</a></h3>')
            if card.summary:
                out.append(f"<p>{e(card.summary)}</p>")
            out.append("</article>")
        out.append("</details>")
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
          coverage: bool = False, bench: bool = False, read: Read | None = None) -> Path:
    tags = versions(root)
    last = tags[0] if tags else None
    made = cards(all_merges(root, last), fetch)
    shown = all_clips(root, last)
    earlier = earlier_versions(root, tags)
    commit = git(root, "rev-parse", "HEAD").strip()
    now = now or dt.datetime.now(dt.timezone.utc)
    shutil.rmtree(out / "clips", ignore_errors=True)
    (out / "clips").mkdir(parents=True)
    for clip in shown:
        shutil.copyfile(root / clip.path, out / "clips" / clip.name)
    films = videos(root)
    shutil.rmtree(out / "videos", ignore_errors=True)
    (out / "videos").mkdir()
    for film in films:
        shutil.copyfile(root / film.path, out / "videos" / film.path.name)
    planned = plan(read, last) if read else Plan([], [])
    page = out / "index.html"
    page.write_text(render(last, made, shown, earlier, commit, now, coverage, bench, planned, films),
                    encoding="utf-8")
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
    args = parser.parse_args(argv)
    page = build(args.root.resolve(), args.out, coverage=args.coverage, bench=args.bench,
                 read=gh_list)
    print(page)
    return 0


if __name__ == "__main__":
    sys.exit(main())
