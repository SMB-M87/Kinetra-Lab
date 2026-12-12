#!/usr/bin/env python3
"""Writes the experiment history page, /bench/ of the Pages site: per experiment of charts.json
a line chart of each charted column, one line per variant, the wall time, and the commit ranges in
which a variant's results changed. One static HTML file with inline SVG, no scripts. See
tools/bench/history/README.md.

Usage: tools/bench/history/build_page.py --data results.jsonl --out <dir> [--root <Lab checkout>]

The checkout names the pull requests merged between two points (main's first-parent history);
without it, or for commits it lacks, a change names only its range.
"""

from __future__ import annotations

import argparse
import dataclasses
import datetime as dt
import html
import json
import re
import subprocess
import sys
from pathlib import Path

LAB_REPO = "SMB-M87/Kinetra-Lab"
SHOWN = 100
CHANGES_SHOWN = 40
MERGE_SUBJECT = re.compile(r"^Merge pull request #(\d+) from ")
SQUASH_SUBJECT = re.compile(r"\(#(\d+)\)$")
# The wall time's chart.
WIDTH, HEIGHT = 728, 180
LEFT, RIGHT, TOP, BOTTOM = 64, 12, 12, 26
# A sparkline per variant and column, each on its own scale, which spans at least 2 % of its
# values: one variant far off the others hides no step of another.
SPARK_W, SPARK_H = 112, 34
MIN_SPAN = 0.02


@dataclasses.dataclass
class Sample:
    """One point's entry for one experiment."""
    commit: str
    date: str
    compiler: str
    entry: dict

    @property
    def key(self) -> tuple[str, str]:
        """What must hold for two samples to compare: the experiment's text and the compiler."""
        return (self.entry["fingerprint"], self.compiler)


@dataclasses.dataclass
class Change:
    before: Sample
    after: Sample
    what: list[str]
    pulls: list[int] | None


def load(data: Path) -> list[dict]:
    """The points in commit order (date, then the order appended); a broken line is skipped."""
    points = []
    if data.exists():
        for index, line in enumerate(data.read_text(encoding="utf-8").splitlines()):
            if not line.strip():
                continue
            try:
                point = json.loads(line)
                points.append((point["date"], index, point))
            except (json.JSONDecodeError, KeyError, TypeError):
                print(f"build_page: line {index + 1} of {data} skipped", file=sys.stderr)
    return [point for _, _, point in sorted(points, key=lambda item: item[:2])]


def samples(points: list[dict], file: str) -> list[Sample]:
    found = []
    for point in points:
        for entry in point.get("experiments", []):
            if entry.get("file") == file:
                found.append(Sample(point["commit"], point["date"], point.get("compiler", ""), entry))
    return found


def pooled(entry: dict, variant: str, column: str) -> float | None:
    """The mean over the scenarios that have the column of each scenario's mean, as
    comparison.csv pools a baseline mean."""
    body = entry["variants"].get(variant)
    if body is None:
        return None
    values = [cell["means"][column] for cell in body["scenarios"].values() if column in cell["means"]]
    return sum(values) / len(values) if values else None


def pulls_between(root: Path | None, before: str, after: str) -> list[int] | None:
    """The pull requests merged on main's first-parent line after `before` up to `after`."""
    if root is None:
        return None
    try:
        log = subprocess.run(["git", "-C", str(root), "log", "--first-parent", "--format=%s",
                              f"{before}..{after}"], check=True, capture_output=True, text=True).stdout
    except (OSError, subprocess.CalledProcessError):
        return None
    found = []
    for subject in log.splitlines():
        match = MERGE_SUBJECT.match(subject) or SQUASH_SUBJECT.search(subject)
        if match:
            found.append(int(match.group(1)))
    return sorted(found)


def number(value: float) -> str:
    """Four significant digits, whole numbers from 10,000 on."""
    return f"{value:,.0f}" if abs(value) >= 10_000 else f"{value:.4g}"


def relative(before: float, after: float) -> str:
    if before == 0:
        return ""
    return f" ({(after - before) / abs(before) * 100:+.1f} %)"


def changes(series: list[Sample], charts: list[dict], root: Path | None) -> list[Change]:
    """Every pair of neighbouring samples whose results differ, newest first."""
    labels = {chart["column"]: chart for chart in charts}
    found = []
    for before, after in zip(series, series[1:]):
        what = []
        if before.entry["fingerprint"] != after.entry["fingerprint"]:
            what.append("The experiment's file changed: a new line starts.")
        elif before.compiler != after.compiler:
            what.append(f"The compiler changed, {before.compiler} to {after.compiler}: a new line starts.")
        else:
            names = sorted(set(before.entry["variants"]) | set(after.entry["variants"]))
            for variant in names:
                old = before.entry["variants"].get(variant)
                new = after.entry["variants"].get(variant)
                if old is None or new is None:
                    what.append(f"{variant}: {'added' if old is None else 'removed'}.")
                    continue
                if old["digest"] == new["digest"]:
                    continue
                moved = []
                for column, chart in labels.items():
                    a = pooled(before.entry, variant, column)
                    b = pooled(after.entry, variant, column)
                    if a is None or b is None or a == b:
                        continue
                    verdict = ""
                    if chart.get("better") in ("higher", "lower"):
                        up = b > a
                        verdict = " better" if up == (chart["better"] == "higher") else " worse"
                    moved.append(f"{chart['label']} {number(a)} → {number(b)}{relative(a, b)}{verdict}")
                what.append(f"{variant}: " + ("; ".join(moved) if moved
                                               else "results changed, no charted mean moved") + ".")
        if what:
            found.append(Change(before, after, what, pulls_between(root, before.commit, after.commit)))
    return list(reversed(found))


def day(stamp: str) -> str:
    try:
        when = dt.datetime.fromisoformat(stamp.replace("Z", "+00:00"))
    except ValueError:
        return stamp
    return f"{when.day} {when:%b %Y}"


def scale(values: list[float], top: float, bottom: float):
    """A y mapping over `values` that spans at least MIN_SPAN of their middle, so a change of a
    fraction of a percent stays small while a lasting step of a few percent shows plainly."""
    low, high = min(values), max(values)
    middle = (low + high) / 2
    span = max(high - low, abs(middle) * MIN_SPAN, 1e-9)
    low, high = middle - span / 2, middle + span / 2
    return lambda v: top + (high - v) / (high - low) * (bottom - top)


def runs_of(shown: list[Sample], line: list[float | None]) -> list[list[int]]:
    """The indices of each stretch of comparable values: a missing value or a new experiment
    text or compiler starts a new stretch, so no line joins results that do not compare."""
    found: list[list[int]] = [[]]
    for i, value in enumerate(line):
        if value is None or (i > 0 and shown[i].key != shown[i - 1].key):
            found.append([])
        if value is not None:
            found[-1].append(i)
    return [run for run in found if run]


def tip(label: str, value: float, sample: Sample, unit: str = "") -> str:
    return f"{label}: {number(value)}{unit} · {sample.commit[:7]} · {day(sample.date)}"


def sparkline(label: str, shown: list[Sample], line: list[float | None]) -> str:
    """One variant's one column over the drawn samples, on its own scale."""
    e = html.escape
    values = [v for v in line if v is not None]
    if not values:
        return '<span class="dim">–</span>'
    w, h, pad = SPARK_W, SPARK_H, 5
    step = (w - 2 * pad) / max(len(shown) - 1, 1)
    y = scale(values, pad, h - pad)
    out = [f'<svg class="spark" viewBox="0 0 {w} {h}" role="img" aria-label="{e(label)}">']
    for run in runs_of(shown, line):
        if len(run) > 1:
            out.append('<polyline points="' + " ".join(
                f"{pad + i * step:.1f},{y(line[i]):.1f}" for i in run) + '"/>')  # type: ignore[arg-type]
    last = max(i for i, v in enumerate(line) if v is not None)
    for i, value in enumerate(line):
        if value is not None:
            mark = "last" if i == last else "hit"
            out.append(f'<g><circle class="{mark}" cx="{pad + i * step:.1f}" cy="{y(value):.1f}" '
                       f'r="{3 if i == last else 6}"/><title>{e(tip(label, value, shown[i]))}</title></g>')
    out.append("</svg>")
    newest = line[last]
    return "".join(out) + f'<div class="value">{e(number(newest))}</div>'  # type: ignore[arg-type]


def wall_chart(shown: list[Sample]) -> str:
    """The experiment's wall time, one line on a wide chart from zero."""
    e = html.escape
    line = [s.entry["wall_s"] for s in shown]
    high = max(line) * 1.1 or 1.0
    plot_w, plot_h = WIDTH - LEFT - RIGHT, HEIGHT - TOP - BOTTOM
    step = plot_w / max(len(shown) - 1, 1)

    def x(i: int) -> float:
        return LEFT + (i * step if len(shown) > 1 else plot_w / 2)

    def y(v: float) -> float:
        return TOP + (high - v) / high * plot_h

    out = [f'<svg viewBox="0 0 {WIDTH} {HEIGHT}" role="img" aria-label="Wall time">']
    for value in (0.0, high / 2, high):
        out.append(f'<line class="grid" x1="{LEFT}" x2="{WIDTH - RIGHT}" y1="{y(value):.1f}" y2="{y(value):.1f}"/>')
        out.append(f'<text class="axis" x="{LEFT - 6}" y="{y(value) + 4:.1f}" text-anchor="end">{e(number(value))} s</text>')
    out.append(f'<text class="axis" x="{LEFT}" y="{HEIGHT - 6}">{e(day(shown[0].date))}</text>')
    if len(shown) > 1:
        out.append(f'<text class="axis" x="{WIDTH - RIGHT}" y="{HEIGHT - 6}" text-anchor="end">'
                   f"{e(day(shown[-1].date))}</text>")
    for run in runs_of(shown, line):  # type: ignore[arg-type]
        if len(run) > 1:
            out.append('<polyline points="' + " ".join(f"{x(i):.1f},{y(line[i]):.1f}" for i in run) + '"/>')
    for i, value in enumerate(line):
        out.append(f'<g><circle class="hit" cx="{x(i):.1f}" cy="{y(value):.1f}" r="8"/>'
                   f'<circle cx="{x(i):.1f}" cy="{y(value):.1f}" r="4"/>'
                   f"<title>{e(tip('wall time', value, shown[i], ' s'))}</title></g>")
    out.append("</svg>")
    return "".join(out)


def change_html(change: Change) -> str:
    e = html.escape
    a, b = change.before.commit, change.after.commit
    url = f"https://github.com/{LAB_REPO}/compare/{a}...{b}"
    if change.pulls is None:
        merged = ""
    elif change.pulls:
        links = ", ".join(f'<a href="https://github.com/{LAB_REPO}/pull/{n}">#{n}</a>' for n in change.pulls)
        merged = f" · merged in it: {links}"
    else:
        merged = " · no pull request merged in it"
    items = "".join(f"<li>{e(line)}</li>" for line in change.what)
    return (f'<article><div class="dim">After <a href="{e(url)}">{e(a[:7])}…{e(b[:7])}</a>, '
            f"{e(day(change.after.date))}{merged}</div><ul>{items}</ul></article>")


STYLE = """
:root { color-scheme: light dark; --accent: #264c66; --link: #264c66; --text: #1b1f24;
  --dim: #57606a; --bg: #f6f8fa; --card: #ffffff; --line: #d0d7de; --series: #257de0; }
@media (prefers-color-scheme: dark) {
  :root { --link: #8fb8d4; --text: #d8dee4; --dim: #9aa4ae; --bg: #090b12; --card: #0f1a29;
    --line: #22303f; --series: #338ced; } }
* { box-sizing: border-box; }
body { margin: 0; background: var(--bg); color: var(--text);
  font: 16px/1.5 system-ui, -apple-system, "Segoe UI", sans-serif; }
main { max-width: 760px; margin: 0 auto; padding: 24px 16px 48px; }
header { border-bottom: 4px solid var(--accent); padding-bottom: 12px; margin-bottom: 24px; }
h1 { margin: 0 0 4px; font-size: 1.6rem; }
h2 { font-size: 1.2rem; margin: 40px 0 8px; }
h3 { font-size: 1rem; margin: 24px 0 4px; }
a { color: var(--link); }
.dim, time { color: var(--dim); font-size: 0.9rem; }
nav a { margin-right: 16px; }
figure, .grid-wrap { margin: 0 0 8px; background: var(--card); border: 1px solid var(--line);
  border-radius: 6px; padding: 8px; }
.grid-wrap { overflow-x: auto; }
svg { display: block; width: 100%; height: auto; }
svg .grid { stroke: var(--line); stroke-width: 1; }
svg .axis { fill: var(--dim); font-size: 12px; }
svg polyline { fill: none; stroke: var(--series); stroke-width: 2; stroke-linejoin: round; }
svg circle { fill: var(--series); stroke: var(--card); stroke-width: 2; }
svg circle.hit { fill: transparent; stroke: none; }
svg.spark { width: 112px; }
svg.spark circle.last { stroke-width: 1; }
table.results { border-collapse: collapse; font-size: 0.85rem; }
table.results th { color: var(--dim); font-weight: normal; text-align: left; vertical-align: bottom;
  padding: 0 8px 4px 0; }
table.results td { padding: 4px 8px 4px 0; vertical-align: top; border-top: 1px solid var(--line); }
table.results td.variant { padding-top: 10px; white-space: nowrap; }
.value { font-variant-numeric: tabular-nums; }
article { background: var(--card); border: 1px solid var(--line); border-left: 4px solid var(--accent);
  border-radius: 6px; padding: 8px 16px; margin-bottom: 8px; }
article ul { margin: 4px 0 0; padding-left: 20px; }
"""


def section(experiment: dict, series: list[Sample], root: Path | None) -> list[str]:
    e = html.escape
    file = experiment["file"]
    lab = series[-1].entry["lab"] if series else Path(file).parts[1]
    out = [f'<h2 id="{e(lab)}">{e(lab)}: <a href="https://github.com/{LAB_REPO}/blob/main/{e(file)}">'
           f"{e(Path(file).name)}</a></h2>"]
    if not series:
        return out + ['<p class="dim">No results yet.</p>']
    shown = series[-SHOWN:]
    variants = sorted({v for sample in series for v in sample.entry["variants"]})
    newest = series[-1]
    runs = sum(cell["runs"] for body in newest.entry["variants"].values()
               for cell in body["scenarios"].values())
    out.append(f'<p class="dim">{len(series)} measured commits, the last {len(shown)} drawn, oldest '
               "left. Each value is the mean over the scenarios of each scenario's mean of its seeds; "
               f"newest: {runs} runs at {e(newest.commit[:7])}. Each line has its own scale, spanning "
               "at least 2 % of its values; hover a point for its commit and value.</p>")
    arrows = {"higher": " ↑", "lower": " ↓"}
    head = "".join(f"<th>{e(chart['label'])}{arrows.get(chart.get('better'), '')}</th>"
                   for chart in experiment["charts"])
    out.append('<div class="grid-wrap"><table class="results">'
               f"<tr><th>Variant</th>{head}</tr>")
    for variant in variants:
        cells = []
        for chart in experiment["charts"]:
            line = [pooled(s.entry, variant, chart["column"]) for s in shown]
            cells.append(f"<td>{sparkline(f'{variant}, ' + chart['label'], shown, line)}</td>")
        out.append(f'<tr><td class="variant">{e(variant)}</td>{"".join(cells)}</tr>')
    out.append("</table></div>")
    out.append('<p class="dim">↑ higher is better, ↓ lower is better.</p>')
    out.append("<h3>Wall time of the whole experiment</h3>")
    out.append('<p class="dim">Measured once on a shared CI runner, whose speed varies by 10 % and '
               "more from run to run: only a step that lasts over many commits means something.</p>")
    out.append(f"<figure>{wall_chart(shown)}</figure>")
    found = changes(series, experiment["charts"], root)
    out.append(f"<h3>Where the results changed ({len(found)})</h3>")
    out.append('<p class="dim">A change lies somewhere in the range of commits between two measured '
               "ones: CI measures every push to main whose build ran; a docs-only push is not measured.</p>")
    if not found:
        out.append('<p class="dim">Every measured commit gave the same results.</p>')
    out += [change_html(change) for change in found[:CHANGES_SHOWN]]
    return out


def render(points: list[dict], charts: dict, root: Path | None, now: dt.datetime) -> str:
    e = html.escape
    out = [
        "<!doctype html>", '<html lang="en">', "<head>", '<meta charset="utf-8">',
        '<meta name="viewport" content="width=device-width, initial-scale=1">',
        "<title>Kinetra-Lab experiment results</title>", '<link rel="icon" href="../icon-192.png">',
        f"<style>{STYLE}</style>", "</head>", "<body>", "<main>", "<header>",
        "<h1>Kinetra-Lab experiment results</h1>",
        '<p class="dim">The standard experiments of the <a href="https://github.com/'
        f'{LAB_REPO}/blob/main/tools/bench/README.md">experiment harness</a>, run by CI after each push '
        "to main. Seeded runs give the same results for the same code, so a line moves only where a "
        f'commit changed what the labs do. Updated <time datetime="{e(now.isoformat(timespec="minutes"))}">'
        f'{e(now.strftime("%Y-%m-%d %H:%M"))} UTC</time>.</p>',
        '<nav><a href="../progress/">Progress</a><a href="../">Play in your browser</a>'
        f'<a href="https://github.com/{LAB_REPO}">Kinetra-Lab</a></nav>',
        "</header>",
    ]
    if not points:
        out.append('<p class="dim">No results yet: the first push to main that CI measures brings them.</p>')
    else:
        for experiment in charts["experiments"]:
            out += section(experiment, samples(points, experiment["file"]), root)
    out += ["</main>", "</body>", "</html>", ""]
    return "\n".join(out)


def build(data: Path, charts_file: Path, out: Path, root: Path | None,
          now: dt.datetime | None = None) -> Path:
    charts = json.loads(charts_file.read_text(encoding="utf-8"))
    now = now or dt.datetime.now(dt.timezone.utc)
    out.mkdir(parents=True, exist_ok=True)
    page = out / "index.html"
    page.write_text(render(load(data), charts, root, now), encoding="utf-8")
    return page


def main(argv: list[str] | None = None) -> int:
    here = Path(__file__).resolve().parent
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--data", type=Path, required=True, help="results.jsonl of the data branch")
    parser.add_argument("--out", type=Path, required=True, help="the folder of the page")
    parser.add_argument("--charts", type=Path, default=here / "charts.json", help="what to chart")
    parser.add_argument("--root", type=Path, default=here.parents[2],
                        help="the Lab checkout, for the pull requests between two points")
    args = parser.parse_args(argv)
    print(build(args.data, args.charts, args.out, args.root.resolve()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
