#!/usr/bin/env python3
"""Stamps main's web build at the site's root with its commit and the time of its build.

The site's root shows the web build of main's newest merge (decided with the user on
2026-12-18, SMB-M87/Kinetra-Lab#1013). site.yml unpacks the kinetra-lab-web artifact of CI's
newest green run of a push to main into site/; this script then writes that run's commit and
time into site/index.html, in its title and in a badge, so that feedback names a state of main.
It changes nothing else.

The artifact is data from another workflow: the commit and the time are checked before they go
into the page, and nothing in the artifact runs. See tools/progress/README.md.
"""

from __future__ import annotations

import argparse
import datetime as dt
import html
import re
import sys
from pathlib import Path

LAB_REPO = "SMB-M87/Kinetra-Lab"

BADGE_STYLE = (
    "#main-badge { position: fixed; bottom: 12px; left: 12px; z-index: 1; padding: 6px 12px;"
    " border-radius: 6px; background: #264c66; color: #ffffff;"
    " font: 14px system-ui, sans-serif; }"
    " #main-badge a { color: #ffffff; }"
)

# Shown until the first key, click or touch elsewhere, as head.html's "What is new", so that it
# never covers a lab; not when the query opens a lab directly (?arg=...).
SHOW_UNTIL_FIRST_INPUT = """<script>
  window.addEventListener('DOMContentLoaded', () => {{
    if (new URLSearchParams(location.search).has('arg')) return;
    const holder = document.createElement('template');
    holder.innerHTML = {markup};
    const element = holder.content.firstElementChild;
    document.body.appendChild(element);
    const hide = (event) => {{
      if (element.contains(event.target)) return;
      element.remove();
      for (const type of ['pointerdown', 'keydown']) window.removeEventListener(type, hide, true);
    }};
    for (const type of ['pointerdown', 'keydown']) window.addEventListener(type, hide, true);
  }});
</script>
"""


class PageError(ValueError):
    """A page or a value that this script refuses to stamp."""


def check_commit(commit: str) -> str:
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise PageError(f"not a full commit sha: {commit!r}")
    return commit


def check_time(built: str) -> dt.datetime:
    """GitHub's time of a run, such as 2026-12-18T12:37:05Z, in UTC."""
    if not re.fullmatch(r"\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ", built):
        raise PageError(f"not a UTC time like 2026-12-18T12:37:05Z: {built!r}")
    try:
        return dt.datetime.strptime(built, "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=dt.timezone.utc)
    except ValueError as error:  # the form is right, the date is not, such as 2026-02-30
        raise PageError(f"not a real time: {built!r}") from error


def js_string(text: str) -> str:
    """A JavaScript string literal of `text` that is safe inside a <script> element."""
    escaped = text.replace("\\", "\\\\").replace("'", "\\'").replace("<", "\\x3c")
    return f"'{escaped}'"


def stamp_page(page: str, commit: str, built: dt.datetime) -> str:
    """The page with the commit and the time in its title and in its badge."""
    short = commit[:7]
    when = built.strftime("%Y-%m-%d %H:%M")
    page, titles = re.subn(r"<title>[^<]*</title>", f"<title>Kinetra-Lab main {short}</title>", page, count=1)
    if titles != 1:
        raise PageError("the page has no <title>")
    if page.count("</body>") != 1:
        raise PageError("the page has not exactly one </body>")
    url = f"https://github.com/{LAB_REPO}/commit/{commit}"
    versions = f"https://github.com/{LAB_REPO}/releases"
    badge = (f'<div id="main-badge">main at <a href="{html.escape(url)}">{short}</a>, built {when} UTC'
             f' · <a href="{html.escape(versions)}">versions</a></div>')
    tags = f"<style>{BADGE_STYLE}</style>\n" + SHOW_UNTIL_FIRST_INPUT.format(markup=js_string(badge))
    return page.replace("</body>", tags + "</body>", 1)


def stamp(site: Path, commit: str, built: str) -> None:
    """Stamps site/index.html; raises PageError and changes nothing when the page or a value is
    not as expected."""
    commit = check_commit(commit)
    when = check_time(built)
    page = site / "index.html"
    if page.is_symlink() or not page.is_file():
        raise PageError(f"{page} is not a file")
    page.write_text(stamp_page(page.read_text(encoding="utf-8"), commit, when), encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--site", type=Path, required=True, help="the site's folder, with main's web build at its root")
    parser.add_argument("--commit", required=True, help="the full sha of main's build")
    parser.add_argument("--built", required=True, help="when CI's run of that build ended, such as 2026-12-18T12:37:05Z")
    args = parser.parse_args(argv)
    try:
        stamp(args.site, args.commit, args.built)
    except PageError as error:
        print(f"main_page.py: {error}", file=sys.stderr)
        return 1
    print(args.site / "index.html")
    return 0


if __name__ == "__main__":
    sys.exit(main())
