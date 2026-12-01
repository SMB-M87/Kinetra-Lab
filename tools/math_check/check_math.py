#!/usr/bin/env python3
"""Fails on mathematics in Lab's applications that the allowlist does not name.

Mathematics lives in Kinetra (the agent guide's Lab boundaries). This check reads the sources
under labs/*/src and labs/*/include, without comments and string literals, and counts per file
the lines that match a suspect pattern (RULES below). Every count must equal the count that
tools/math_check/allowlist.txt records for that file and rule:

- more than recorded is new mathematics: call the Kinetra function, or add it to Kinetra;
- fewer than recorded is a stale line: lower its count or remove it, so the list only shrinks.

With --base REF the check also compares the `current` lines with the allowlist at REF: their
total per rule may not grow, so a case can move between files but a new one needs an
`exception` line with its reason.

Run: python3 tools/math_check/check_math.py [--base origin/main] [--list]
Exit status: 0 clean, 1 findings, 2 usage or Git error. Needs only Python 3, and Git for --base.
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from collections import Counter
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ALLOWLIST = Path("tools/math_check/allowlist.txt")
SOURCE_DIRECTORIES = ("src", "include")
SUFFIXES = {".h", ".hpp", ".cpp", ".inl"}

# A call of a C or std function: not a member, not one of another namespace such as kinetra::.
_CALL = r"(?<![\w.>:])(?:std\s*::\s*)?(?:{names})[fl]?\s*\("
_NAME = r"[A-Za-z_]\w*(?:(?:\.|->)\w+)*"


@dataclass(frozen=True)
class Rule:
    name: str
    pattern: re.Pattern[str]
    hint: str


def _rule(name: str, pattern: str, hint: str) -> Rule:
    return Rule(name, re.compile(pattern), hint)


RULES = (
    _rule("trig", _CALL.format(names="sin|cos|tan|asin|acos|atan2|atan"),
          "geometry: kinetra::unit_vector, rotated, signed_angle, lead_angle (kinetra/simulation/math.h)"),
    _rule("root", _CALL.format(names="sqrt|hypot|cbrt"),
          "geometry: kinetra::length, distance, normalized, distance_to_segment"),
    _rule("wrap", _CALL.format(names="remainder|fmod"),
          "geometry: kinetra::wrapped_angle; a position along a loop belongs with kinetra::loop_length"),
    _rule("pi", r"(?<![\w.])(?:3\.14159|6\.28318|1\.57079)\d*|\bnumbers\s*::\s*pi|\bM_PI\b|\bM_PI_2\b",
          "geometry: an angle computed by hand; kinetra::unit_vector, rotated, wrapped_angle, lerp_angle"),
    _rule("product",
          rf"({_NAME})\.x\s*\*\s*({_NAME})\.x\s*\+\s*\1\.y\s*\*\s*\2\.y"
          rf"|({_NAME})\.x\s*\*\s*({_NAME})\.y\s*-\s*\3\.y\s*\*\s*\4\.x",
          "geometry: kinetra::dot, cross, length"),
    _rule("interpolation",
          rf"\bstd\s*::\s*(?:lerp|midpoint)\b|\bsmoothstep\b"
          rf"|({_NAME})\s*\+\s*\(\s*{_NAME}\s*-\s*\1\s*\)\s*\*"
          rf"|\*\s*\(\s*1(?:\.0*)?f?\s*-\s*({_NAME})\s*\)\s*\+[^;]*\*\s*\2\b",
          "interpolation: kinetra::lerp, lerp_angle"),
    _rule("random",
          r"\bstd\s*::\s*\w+_distribution\b|\bstd\s*::\s*(?:shuffle|sample|generate_canonical)\b"
          r"|(?<![\w.>:])s?rand\s*\(|\b\w*random\w*\s*\(\s*\)\s*\}?\s*[%*/&]",
          "random: kinetra::uniform_unit, uniform_signed_unit, uniform_between, uniform_index"),
    _rule("raster", _CALL.format(names="floor|ceil|round|lround|llround|trunc|nearbyint|rint"),
          "raster: a position to a cell or a count of cells; kinetra::SpatialGrid and the navigation grid"),
)
RULE_NAMES = {rule.name for rule in RULES}
KINDS = ("current", "exception")


def strip_code(text: str) -> str:
    """`text` with comments and string and character literals blanked, every newline kept."""
    out: list[str] = []
    i, n = 0, len(text)

    def blank(end: int) -> None:
        nonlocal i
        out.append("".join(c if c == "\n" else " " for c in text[i:end]))
        i = end

    while i < n:
        c = text[i]
        if text.startswith("//", i):
            end = text.find("\n", i)
            blank(n if end < 0 else end)
        elif text.startswith("/*", i):
            end = text.find("*/", i + 2)
            blank(n if end < 0 else end + 2)
        elif c == '"':
            raw = re.search(r'R$', text[max(0, i - 1):i]) and re.match(r'"([^()\\\s]{0,16})\(', text[i:])
            if raw:
                end = text.find(")" + raw.group(1) + '"', i)
                blank(n if end < 0 else end + len(raw.group(1)) + 2)
            else:
                blank(_literal_end(text, i, '"'))
        elif c == "'":
            # 1'000'000: a digit separator, not a character literal.
            if i > 0 and text[i - 1].isalnum() and i + 1 < n and text[i + 1].isalnum():
                out.append(c)
                i += 1
            else:
                blank(_literal_end(text, i, "'"))
        else:
            out.append(c)
            i += 1
    return "".join(out)


def _literal_end(text: str, start: int, quote: str) -> int:
    i = start + 1
    while i < len(text) and text[i] != quote and text[i] != "\n":
        i += 2 if text[i] == "\\" else 1
    return min(i + 1, len(text))


@dataclass(frozen=True)
class Hit:
    path: str
    line: int
    rule: str
    source: str


def scan_text(path: str, text: str) -> list[Hit]:
    hits = []
    original = text.splitlines()
    for number, line in enumerate(strip_code(text).splitlines(), start=1):
        for rule in RULES:
            if rule.pattern.search(line):
                hits.append(Hit(path, number, rule.name, original[number - 1].strip()))
    return hits


def source_files(root: Path) -> list[Path]:
    files = []
    for lab in sorted((root / "labs").glob("*")):
        for directory in SOURCE_DIRECTORIES:
            files += [p for p in sorted((lab / directory).rglob("*")) if p.suffix in SUFFIXES and p.is_file()]
    return files


def scan(root: Path) -> list[Hit]:
    hits = []
    for path in source_files(root):
        hits += scan_text(path.relative_to(root).as_posix(), path.read_text(encoding="utf-8", errors="replace"))
    return hits


@dataclass(frozen=True)
class Entry:
    kind: str
    path: str
    rule: str
    count: int
    reason: str
    line: int


def parse_allowlist(text: str, name: str = str(ALLOWLIST)) -> tuple[list[Entry], list[str]]:
    """The entries of an allowlist and the errors in its form.

    A line is `current <path> <rule> <count>` or `exception <path> <rule> <count> <reason>`;
    `#` starts a comment.
    """
    entries: list[Entry] = []
    errors: list[str] = []
    seen: set[tuple[str, str]] = set()
    for number, raw in enumerate(text.splitlines(), start=1):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        where = f"{name}:{number}"
        parts = line.split(None, 4)
        if len(parts) < 4:
            errors.append(f"{where}: expected `<current|exception> <path> <rule> <count> [reason]`")
            continue
        kind, path, rule, count = parts[:4]
        reason = parts[4] if len(parts) > 4 else ""
        if kind not in KINDS:
            errors.append(f"{where}: unknown kind `{kind}`; use `current` or `exception`")
        elif rule not in RULE_NAMES:
            errors.append(f"{where}: unknown rule `{rule}`; the rules are {', '.join(sorted(RULE_NAMES))}")
        elif not count.isdigit() or int(count) < 1:
            errors.append(f"{where}: the count `{count}` is not a positive number")
        elif kind == "exception" and not reason:
            errors.append(f"{where}: an exception needs its reason after the count")
        elif kind == "current" and reason:
            errors.append(f"{where}: a `current` line takes no reason; a case that stays is an `exception`")
        elif (path, rule) in seen:
            errors.append(f"{where}: a second line for `{path}` and `{rule}`; keep one")
        else:
            seen.add((path, rule))
            entries.append(Entry(kind, path, rule, int(count), reason, number))
    return entries, errors


def compare(hits: list[Hit], entries: list[Entry]) -> list[str]:
    """One message per file and rule whose count differs from the allowlist's."""
    hints = {rule.name: rule.hint for rule in RULES}
    found = Counter((hit.path, hit.rule) for hit in hits)
    allowed = {(entry.path, entry.rule): entry for entry in entries}
    messages = []
    for key in sorted(set(found) | set(allowed)):
        path, rule = key
        have, entry = found[key], allowed.get(key)
        want = entry.count if entry else 0
        if have > want:
            lines = "".join(f"\n    {h.path}:{h.line}: {h.source}" for h in hits if (h.path, h.rule) == key)
            messages.append(
                f"{path}: {have} `{rule}` line(s), the allowlist has {want}. New mathematics belongs in "
                f"Kinetra ({hints[rule]}).{lines}")
        elif have < want:
            fix = f"lower its count to {have}" if have else "remove the line"
            messages.append(f"{ALLOWLIST}:{entry.line}: `{path}` has {have} `{rule}` line(s), not {want}: {fix}.")
    return messages


def current_totals(entries: list[Entry]) -> Counter[str]:
    totals: Counter[str] = Counter()
    for entry in entries:
        if entry.kind == "current":
            totals[entry.rule] += entry.count
    return totals


def compare_with_base(entries: list[Entry], base_entries: list[Entry], base: str) -> list[str]:
    """One message per rule whose `current` total is larger than at `base`."""
    now, before = current_totals(entries), current_totals(base_entries)
    return [
        f"{ALLOWLIST}: the `current` lines of `{rule}` count {now[rule]}, and {before[rule]} at {base}. The "
        "list of current cases only shrinks: call the Kinetra function, or record a case that stays as "
        "an `exception` line with its reason."
        for rule in sorted(now) if now[rule] > before[rule]
    ]


def allowlist_at(root: Path, ref: str) -> str | None:
    """The allowlist's text at `ref`, or None when that commit has none."""
    if subprocess.run(["git", "-C", str(root), "cat-file", "-e", f"{ref}^{{commit}}"],
                      capture_output=True).returncode != 0:
        raise ValueError(f"`{ref}` is not a commit in this repository")
    shown = subprocess.run(["git", "-C", str(root), "show", f"{ref}:{ALLOWLIST.as_posix()}"],
                           capture_output=True, text=True)
    return shown.stdout if shown.returncode == 0 else None


def allowlist_lines(hits: list[Hit]) -> list[str]:
    counts = Counter((hit.path, hit.rule) for hit in hits)
    return [f"current {path} {rule} {count}" for (path, rule), count in sorted(counts.items())]


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--root", type=Path, default=ROOT, help="the repository root (default: this checkout)")
    parser.add_argument("--base", metavar="REF",
                        help="also fail when the `current` lines count more per rule than at this commit")
    parser.add_argument("--list", action="store_true",
                        help="print every matching line and the `current` lines for them, and exit 0")
    options = parser.parse_args(arguments)
    root = options.root.resolve()

    hits = scan(root)
    if options.list:
        for hit in hits:
            print(f"{hit.path}:{hit.line}: {hit.rule}: {hit.source}")
        print()
        print("\n".join(allowlist_lines(hits)))
        return 0

    path = root / ALLOWLIST
    entries, messages = parse_allowlist(path.read_text(encoding="utf-8") if path.is_file() else "")
    messages += compare(hits, entries)
    if options.base:
        try:
            base_text = allowlist_at(root, options.base)
        except (ValueError, OSError) as error:
            print(f"check_math: {error}", file=sys.stderr)
            return 2
        if base_text is None:
            print(f"check_math: no allowlist at {options.base}; its totals are not compared.")
        else:
            messages += compare_with_base(entries, parse_allowlist(base_text)[0], options.base)

    for message in messages:
        print(message)
    files = len(source_files(root))
    if messages:
        print(f"\ncheck_math: {len(messages)} problem(s) in {files} files. See tools/math_check/README.md.")
        return 1
    print(f"check_math: {files} files, {len(hits)} allowlisted line(s) "
          f"({sum(e.count for e in entries if e.kind == 'current')} current, "
          f"{sum(e.count for e in entries if e.kind == 'exception')} exception), nothing new.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
