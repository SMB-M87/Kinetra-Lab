#!/usr/bin/env python3
"""Show or run the verification that the changed paths of a branch call for.

Usage: python3 tools/verify/verify_impact.py [--base REF] [--files PATH ...] [--run]
       [--graphics] [--fuzz] [--preset PRESET] [--term TEXT ...]

Collects the changed paths (committed since the merge base with REF, default origin/main,
else main, plus uncommitted and untracked files), classifies each with the build-free
patterns of tools/release/needs_build.sh and the rows of tools/verify/impact.md, and prints
the level, the targets and CTest regex per preset, and the commands. A moved external/Kinetra
pointer is classified by its Kinetra range, with Kinetra's table in the same format at
external/Kinetra/tools/verify/impact.md when it exists. A path that no row names is Full.

--run runs the commands: the docs, copies and comments checks, then every build, and the tests of the
dev rows (graphics tests only with --graphics; the fuzz rows, which need Clang with libFuzzer,
only with --fuzz). Exit status: 0, or 1 when a check failed
under --run (2 on a usage, table or Git error).
"""

from __future__ import annotations

import argparse
import os
import re
import shlex
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

LEVELS = ("Docs", "Targeted", "Full")
PRESETS = ("dev", "graphics", "fuzz")
LAB_TABLE = Path("tools/verify/impact.md")
KINETRA = "external/Kinetra"
KINETRA_TABLE = Path("tools/verify/impact.md")
NEEDS_BUILD = Path("tools/release/needs_build.sh")
PATTERN_NAMES = ("docs", "read_anyway", "kinetra_unread", "kinetra_read_anyway")
HEADER = ["Area", "Paths", "Level", "Preset", "Targets", "CTest regex", "Note"]


class TableError(Exception):
    """A table or pattern file that cannot be read."""


@dataclass(frozen=True)
class Row:
    area: str
    include: tuple[str, ...]
    exclude: tuple[str, ...]
    level: str
    preset: str
    targets: tuple[str, ...]
    regex: str
    note: str

    def applies(self, path: str) -> bool:
        return any(glob_match(g, path) for g in self.include) and not any(
            glob_match(g, path) for g in self.exclude
        )

    def names_exactly(self, path: str) -> bool:
        return path in self.include


@dataclass
class Entry:
    """One changed path and what it calls for."""

    path: str
    level: str
    rows: list[Row] = field(default_factory=list)
    reason: str = ""


@dataclass
class Plan:
    entries: list[Entry] = field(default_factory=list)
    kinetra_entries: list[Entry] = field(default_factory=list)
    kinetra_rows: list[Row] = field(default_factory=list)
    notes: list[str] = field(default_factory=list)

    def lab_rows(self) -> list[Row]:
        return unique(row for entry in self.entries for row in entry.rows)

    @property
    def level(self) -> str:
        level = max([e.level for e in self.entries] or ["Docs"], key=LEVELS.index)
        return "Full" if self.several_areas else level

    @property
    def several_areas(self) -> bool:
        return len({row.area for row in self.lab_rows() if row.level != "Docs"}) > 1


def unique(items):
    seen: list = []
    for item in items:
        if item not in seen:
            seen.append(item)
    return seen


def glob_regex(glob: str) -> re.Pattern[str]:
    """`*` within a directory, `**` across directories, `?` one character."""
    out = []
    i = 0
    while i < len(glob):
        if glob.startswith("**/", i):
            out.append("(?:.*/)?")
            i += 3
        elif glob.startswith("**", i):
            out.append(".*")
            i += 2
        elif glob[i] == "*":
            out.append("[^/]*")
            i += 1
        elif glob[i] == "?":
            out.append("[^/]")
            i += 1
        else:
            out.append(re.escape(glob[i]))
            i += 1
    return re.compile("".join(out) + r"\Z")


def glob_match(glob: str, path: str) -> bool:
    return glob_regex(glob).match(path) is not None


CODE = re.compile(r"`([^`]*)`")


def split_cells(line: str) -> list[str]:
    """Split a Markdown table line on `|`, keeping `\\|` as a literal pipe."""
    body = line.strip()
    if not (body.startswith("|") and body.endswith("|")):
        raise TableError(f"not a table line: {line!r}")
    cells = re.split(r"(?<!\\)\|", body[1:-1])
    return [cell.strip().replace("\\|", "|") for cell in cells]


def parse_table(text: str, source: str = "table") -> list[Row]:
    """Parse the one table whose header is HEADER."""
    lines = text.splitlines()
    for start, line in enumerate(lines):
        if line.strip().startswith("|") and split_cells(line) == HEADER:
            break
    else:
        raise TableError(f"{source}: no table with the columns {' | '.join(HEADER)}")
    rows = []
    for number, line in enumerate(lines[start + 2 :], start + 3):
        if not line.strip().startswith("|"):
            break
        cells = split_cells(line)
        if len(cells) != len(HEADER):
            raise TableError(f"{source}:{number}: {len(cells)} cells, expected {len(HEADER)}")
        area, paths, level, preset, targets, regex, note = cells
        globs = CODE.findall(paths)
        include = tuple(g for g in globs if not g.startswith("!"))
        exclude = tuple(g[1:] for g in globs if g.startswith("!"))
        if not area or not include:
            raise TableError(f"{source}:{number}: a row needs an area and a path glob")
        if level not in LEVELS:
            raise TableError(f"{source}:{number}: level {level!r} is not one of {LEVELS}")
        if preset not in PRESETS:
            raise TableError(f"{source}:{number}: preset {preset!r} is not one of {PRESETS}")
        target_list = tuple(t for code in CODE.findall(targets) for t in code.split())
        regexes = CODE.findall(regex)
        if len(regexes) > 1 or (regex and not regexes):
            raise TableError(f"{source}:{number}: the CTest regex must be one code span")
        if regexes:
            try:
                re.compile(regexes[0])
            except re.error as error:
                raise TableError(f"{source}:{number}: bad regex {regexes[0]!r}: {error}")
        rows.append(
            Row(area, include, exclude, level, preset, target_list, regexes[0] if regexes else "", note)
        )
    if not rows:
        raise TableError(f"{source}: the table has no rows")
    return rows


def read_patterns(text: str) -> dict[str, re.Pattern[str]]:
    """The build-free regexes of needs_build.sh, as `name='(...)'` lines."""
    patterns = {}
    for name in PATTERN_NAMES:
        match = re.search(rf"^{name}='([^']*)'$", text, re.MULTILINE)
        if not match:
            raise TableError(f"{NEEDS_BUILD}: no line {name}='...'")
        patterns[name] = re.compile(match.group(1))
    return patterns


@dataclass
class Pointer:
    """A moved Kinetra pointer: its range, or why it could not be read."""

    old: str
    new: str
    paths: list[str] | None
    error: str = ""


def classify(
    paths: list[str],
    rows: list[Row],
    patterns: dict[str, re.Pattern[str]],
    pointer: Pointer | None = None,
    kinetra_rows: list[Row] | None = None,
) -> Plan:
    plan = Plan()
    for path in paths:
        if path == KINETRA:
            classify_pointer(plan, pointer, rows, patterns, kinetra_rows)
            continue
        build_free = patterns["docs"].search(path) and not patterns["read_anyway"].search(path)
        if build_free and not any(row.names_exactly(path) for row in rows):
            plan.entries.append(Entry(path, "Docs", reason="build-free (needs_build.sh)"))
            continue
        matching = [row for row in rows if row.applies(path)]
        if not matching:
            plan.entries.append(Entry(path, "Full", reason="no row in the table: Full"))
            continue
        level = max((row.level for row in matching), key=LEVELS.index)
        plan.entries.append(Entry(path, level, matching))
    return plan


def classify_pointer(plan, pointer, rows, patterns, kinetra_rows) -> None:
    pointer_rows = [row for row in rows if row.applies(KINETRA)]
    if pointer is None or pointer.paths is None:
        reason = pointer.error if pointer else "the Kinetra range is unknown"
        plan.entries.append(Entry(KINETRA, "Full", pointer_rows, f"{reason}: Full"))
        return
    unread, read_anyway = patterns["kinetra_unread"], patterns["kinetra_read_anyway"]
    built = [p for p in pointer.paths if read_anyway.search(p) or not unread.search(p)]
    if not built:
        plan.entries.append(
            Entry(KINETRA, "Docs", reason=f"Kinetra {pointer.old[:7]}..{pointer.new[:7]} is build-free")
        )
        return
    plan.entries.append(
        Entry(KINETRA, "Full", pointer_rows, f"Kinetra {pointer.old[:7]}..{pointer.new[:7]}")
    )
    for kpath in built:
        # Lab's own rows can name Kinetra paths that a Lab test reads, such as its README.
        lab = [row for row in rows if row.applies(f"{KINETRA}/{kpath}")]
        if lab:
            plan.entries.append(Entry(f"{KINETRA}/{kpath}", "Full", lab))
        if kinetra_rows is not None:
            matching = [row for row in kinetra_rows if row.applies(kpath)]
            plan.kinetra_entries.append(
                Entry(kpath, "Full", matching, "" if matching else "no row in Kinetra's table")
            )
            plan.kinetra_rows = unique(plan.kinetra_rows + matching)
    if kinetra_rows is None:
        plan.notes.append(
            f"Kinetra has no {KINETRA}/{KINETRA_TABLE} yet: choose Kinetra's targets from "
            f"{KINETRA}/docs/testing.md#choosing-targeted-tests and run them in {KINETRA}"
        )


@dataclass
class Command:
    argv: list[str]
    cwd: str = "."
    label: str = ""
    # The option that runs an optional command, such as "--graphics"; empty when it always runs.
    optional: str = ""

    def text(self) -> str:
        prefix = f"(cd {self.cwd} && " if self.cwd != "." else ""
        suffix = ")" if prefix else ""
        return prefix + " ".join(shlex.quote(a) for a in self.argv) + suffix


def joined_regex(rows: list[Row]) -> str:
    regexes = unique(row.regex for row in rows if row.regex)
    return regexes[0] if len(regexes) == 1 else "|".join(f"({r})" for r in regexes)


def build_and_test(rows: list[Row], cwd: str, dev_preset: str, graphics: bool, fuzz: bool = False) -> list[Command]:
    commands = []
    for preset in PRESETS:
        # A fuzz build needs Clang with libFuzzer, so the fuzz preset runs only when asked.
        skipped = "--fuzz" if preset == "fuzz" and not fuzz else ""
        group = [row for row in rows if row.preset == preset and row.level != "Docs"]
        name = dev_preset if preset == "dev" else preset
        targets = unique(t for row in group for t in row.targets)
        regex = joined_regex(group)
        if not targets and not regex:
            continue
        if not (Path(cwd) / f"build-{name}" / "CMakeCache.txt").exists():
            commands.append(Command(["cmake", "--preset", name], cwd, f"configure {name}", skipped))
        if targets:
            commands.append(
                Command(["cmake", "--build", "--preset", name, "--target", *targets], cwd, f"build {name}", skipped)
            )
        if regex:
            argv = ["ctest", "--preset", name, "-R", regex]
            if preset == "graphics":
                argv[3:3] = ["-L", "graphics"]
            if preset == "graphics" and not graphics:
                skipped = "--graphics"
            commands.append(Command(argv, cwd, f"test {name}", skipped))
    return commands


def commands_for(
    plan: Plan, base: str, terms: list[str], dev_preset: str, graphics: bool, fuzz: bool = False
) -> list[Command]:
    commands = [Command(["python3", f"{KINETRA}/tools/check_docs.py"], label="docs")]
    copies = ["python3", f"{KINETRA}/tools/check_copies.py", "--base", base]
    for term in terms:
        copies += ["--term", term]
    commands.append(Command(copies, label="copies"))
    commands.append(Command(["python3", f"{KINETRA}/tools/check_comments.py", "--root", ".", "--base", base], label="comments"))
    if plan.level != "Docs":
        commands += build_and_test(plan.lab_rows(), ".", dev_preset, graphics, fuzz)
        commands += build_and_test(plan.kinetra_rows, KINETRA, dev_preset, graphics, fuzz)
    return commands


def git(*args: str, cwd: str = ".") -> str:
    result = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True)
    if result.returncode != 0:
        raise subprocess.CalledProcessError(result.returncode, ["git", *args], result.stdout, result.stderr)
    return result.stdout


def default_base() -> str:
    for ref in ("origin/main", "main"):
        if subprocess.run(["git", "rev-parse", "-q", "--verify", ref], capture_output=True).returncode == 0:
            return ref
    raise TableError("no origin/main or main: pass --base")


def changed_paths(merge_base: str) -> list[str]:
    """Committed, uncommitted and untracked paths, both sides of a rename."""
    committed = git("diff", "--no-renames", "--name-only", merge_base, "HEAD")
    worktree = git("diff", "--no-renames", "--name-only", "--ignore-submodules=dirty", "HEAD")
    untracked = git("ls-files", "--others", "--exclude-standard")
    paths = (committed + worktree + untracked).splitlines()
    return sorted({p for p in paths if p})


def pointer_range(merge_base: str) -> Pointer:
    try:
        old = git("rev-parse", f"{merge_base}:{KINETRA}").strip()
        new = git("rev-parse", "HEAD", cwd=KINETRA).strip()
    except subprocess.CalledProcessError as error:
        return Pointer("", "", None, f"cannot read the Kinetra pointer ({error.stderr.strip()})")
    try:
        paths = git("diff", "--no-renames", "--name-only", old, new, cwd=KINETRA).splitlines()
    except subprocess.CalledProcessError:
        return Pointer(old, new, None, f"Kinetra {old[:7]}..{new[:7]} is not in {KINETRA}'s history")
    return Pointer(old, new, [p for p in paths if p])


def show(plan: Plan, commands: list[Command]) -> None:
    print("Changed paths:")
    for entry in plan.entries or [Entry("(none)", "Docs")]:
        rows = ", ".join(f"{r.area} {r.level} {r.preset}" for r in entry.rows)
        detail = "; ".join(x for x in (rows, entry.reason) if x)
        print(f"  {entry.level:<8} {entry.path}" + (f"  [{detail}]" if detail else ""))
    for entry in plan.kinetra_entries:
        rows = ", ".join(f"{r.area} {r.level} {r.preset}" for r in entry.rows) or entry.reason
        print(f"  Kinetra  {entry.path}  [{rows}]")
    print(f"\nLevel: {plan.level}" + (" (rows of more than one area)" if plan.several_areas else ""))
    for row in unique(plan.lab_rows() + plan.kinetra_rows):
        if row.note:
            print(f"  {row.area}: {row.note}")
    for note in plan.notes:
        print(f"  {note}")
    print("\nCommands:")
    for command in commands:
        print(f"  {command.text()}" + (f"    # optional, {command.optional} runs it" if command.optional else ""))
    print("\nAlso: git grep --recurse-submodules -n -i '<word>' for each key word the change moves or renames.")
    if plan.level == "Full":
        print("Full: verified when the pull request's checks pass; push and read them.")
    elif plan.level == "Targeted":
        print("Targeted: the last check of a branch that changed code is Full (the pull request's CI).")


def run(commands: list[Command]) -> int:
    failed = []
    results = []
    for command in commands:
        if command.optional:
            results.append((command, "not run", f"optional, {command.optional} runs it"))
            continue
        print(f"\n$ {command.text()}", flush=True)
        status = subprocess.run(command.argv, cwd=command.cwd).returncode
        results.append((command, "passed" if status == 0 else "failed", f"exit {status}" if status else ""))
        if status != 0:
            failed.append(command)
            if command.label.startswith("configure") or command.label.startswith("build"):
                # Tests of a build that failed would only repeat the failure.
                break
    print("\n| Check | Result | Note |\n| --- | --- | --- |")
    for command, result, note in results:
        print(f"| `{command.text()}` | {result} | {note} |")
    return 1 if failed else 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--base", help="ref whose merge base with HEAD is compared (default: origin/main, else main)")
    parser.add_argument("--files", nargs="+", metavar="PATH", help="classify these paths instead of the branch")
    parser.add_argument("--run", action="store_true", help="run the checks instead of only showing them")
    parser.add_argument("--graphics", action="store_true", help="with --run, also run the graphics tests")
    parser.add_argument("--fuzz", action="store_true", help="with --run, also build and run the fuzz rows (Clang)")
    parser.add_argument("--preset", default="dev", help="preset for the dev rows, such as release (default: dev)")
    parser.add_argument("--term", action="append", default=[], help="an old wording for check_copies.py")
    args = parser.parse_args(argv)

    try:
        root = Path(git("rev-parse", "--show-toplevel").strip())
    except subprocess.CalledProcessError:
        print("verify_impact: not in a Git checkout", file=sys.stderr)
        return 2
    os.chdir(root)
    try:
        rows = parse_table(LAB_TABLE.read_text(encoding="utf-8"), str(LAB_TABLE))
        patterns = read_patterns(NEEDS_BUILD.read_text(encoding="utf-8"))
        kinetra_table = Path(KINETRA) / KINETRA_TABLE
        kinetra_rows = (
            parse_table(kinetra_table.read_text(encoding="utf-8"), str(kinetra_table))
            if kinetra_table.exists()
            else None
        )
        base = args.base or default_base()
        merge_base = git("merge-base", base, "HEAD").strip()
        paths = args.files if args.files else changed_paths(merge_base)
        pointer = pointer_range(merge_base) if KINETRA in paths else None
    except (TableError, OSError) as error:
        print(f"verify_impact: {error}", file=sys.stderr)
        return 2
    except subprocess.CalledProcessError as error:
        print(f"verify_impact: {' '.join(error.cmd)} failed: {error.stderr.strip()}", file=sys.stderr)
        return 2

    plan = classify(paths, rows, patterns, pointer, kinetra_rows)
    commands = commands_for(plan, base, args.term, args.preset, args.graphics, args.fuzz)
    show(plan, commands)
    return run(commands) if args.run else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except BrokenPipeError:
        # The plan piped into head or less that closed early.
        sys.exit(0)
