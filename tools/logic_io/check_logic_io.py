#!/usr/bin/env python3
"""Fails on file access in an application's logic that the allowlist does not name.

Logic is headless and keeps no saved data: a program's composition root and its presentation
write files through kinetra_lab_storage (the agent guide's Lab boundaries). This check reads the
sources that labs/*/CMakeLists.txt give every target `kinetra_<name>_logic` (add_library and
target_sources; a source in the build folder is generated and skipped, any other `${...}` fails)
and the headers they include from labs/, quoted or in angle brackets, without comments and string
literals. It counts per file the lines that open a file stream, call a C file function or change
the file system, also through another alias of std::filesystem (RULES below). It does not see
POSIX open and write, std::remove(path) (spelled like the algorithm), or an alias of
std::filesystem declared in a header and used in another file. Every count must equal the count
that tools/logic_io/allowlist.txt records for that file and rule:

- more than recorded is new file access in logic: hand the text to the caller, or take it in;
- fewer than recorded is a stale line: lower its count or remove it, so the list only shrinks.

With --base REF the check also compares the allowlist with the one at REF: a file and rule not
there, or a count above it, is new file access in logic.

Run: python3 tools/logic_io/check_logic_io.py [--base origin/main] [--list]
Exit status: 0 clean, 1 findings, 2 usage or Git error. Needs only Python 3, and Git for --base.
"""

from __future__ import annotations

import argparse
import importlib.util
import re
import subprocess
import sys
from collections import Counter
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ALLOWLIST = Path("tools/logic_io/allowlist.txt")
SUFFIXES = {".h", ".hpp", ".cpp", ".inl"}
LOGIC_TARGET = re.compile(r"(?:add_library|target_sources)\s*\(\s*(kinetra_\w+_logic)\b([^)]*)\)", re.DOTALL)
INCLUDE = re.compile(r'^\s*#\s*include\s*["<]([^">]+)[">]', re.MULTILINE)
FS_ALIAS = re.compile(r"\bnamespace\s+(\w+)\s*=\s*(?:::\s*)?std\s*::\s*filesystem\b")
FS_NAMES = (r"(?:create_director(?:y|ies)|create_(?:hard_|directory_)?(?:link|symlink)"
            r"|remove(?:_all)?|rename|copy(?:_file|_symlink)?|resize_file|permissions|last_write_time)\s*\(")
GENERATED = "${CMAKE_CURRENT_BINARY_DIR}/"


def _load_strip_code():
    path = Path(__file__).resolve().parents[1] / "math_check" / "check_math.py"
    spec = importlib.util.spec_from_file_location("kinetra_lab_check_math", path)
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module.strip_code


strip_code = _load_strip_code()


@dataclass(frozen=True)
class Rule:
    name: str
    pattern: re.Pattern[str]
    hint: str


RULES = (
    Rule("stream", re.compile(r"(?<![\w.>])(?:std\s*::\s*)?(?:basic_)?w?(?:[io]?fstream|filebuf)\b"),
         "a file stream: return the text, or take it as a parameter"),
    Rule("c_file", re.compile(r"(?<![\w.>])(?<!\w::)(?<!\w\s::)(?:std\s*::\s*|::\s*)?(?:(?:_w)?(?:fopen|freopen)|fwrite|fputs|fprintf|fclose|rename)\s*\("),
         "a C file function: return the text, or take it as a parameter"),
    Rule("fs_write", re.compile(r"\b(?:filesystem|fs)\s*::\s*" + FS_NAMES
                                + r"|\busing\s+namespace\s+(?:::\s*)?std\s*::\s*filesystem\b"),
         "a change to the file system: let the composition root make it through kinetra_lab_storage"),
)
RULE_NAMES = {rule.name for rule in RULES}


@dataclass(frozen=True)
class Hit:
    path: str
    line: int
    rule: str
    source: str


def scan_text(path: str, text: str) -> list[Hit]:
    hits = []
    original = text.splitlines()
    code = strip_code(text)
    aliases = sorted(set(FS_ALIAS.findall(code)) - {"fs", "filesystem"})
    alias = re.compile(r"\b(?:" + "|".join(aliases) + r")\s*::\s*" + FS_NAMES) if aliases else None
    for number, line in enumerate(code.splitlines(), start=1):
        for rule in RULES:
            if rule.pattern.search(line) or (rule.name == "fs_write" and alias and alias.search(line)):
                hits.append(Hit(path, number, rule.name, original[number - 1].strip()))
    return hits


def logic_sources(root: Path) -> tuple[dict[str, list[Path]], list[str]]:
    targets: dict[str, list[Path]] = {}
    unread = []
    for cmake in sorted((root / "labs").glob("*/CMakeLists.txt")):
        text = re.sub(r"#[^\n]*", "", cmake.read_text(encoding="utf-8"))
        for match in LOGIC_TARGET.finditer(text):
            files = targets.setdefault(match.group(1), [])
            where = f"{cmake.relative_to(root).as_posix()}: {match.group(1)}"
            for token in match.group(2).split():
                token = token.strip('"').replace("${CMAKE_CURRENT_SOURCE_DIR}/", "")
                if token.startswith(GENERATED):
                    continue
                if "$" in token:
                    unread.append(f"{where} names `{token}`, which the check cannot read: "
                                  "name the source files themselves")
                elif Path(token).suffix in SUFFIXES:
                    if (cmake.parent / token).is_file():
                        files.append(cmake.parent / token)
                    else:
                        unread.append(f"{where} names `{token}`, which is no file next to its CMakeLists.txt")
    return targets, unread


def include_roots(root: Path) -> list[Path]:
    labs = sorted(p for p in (root / "labs").glob("*") if p.is_dir())
    return [lab / part for lab in labs for part in ("include", "src") if (lab / part).is_dir()]


def logic_files(root: Path) -> list[Path]:
    roots = include_roots(root)
    labs = (root / "labs").resolve()
    seen: set[Path] = set()
    pending = [path.resolve() for paths in logic_sources(root)[0].values() for path in paths]
    while pending:
        path = pending.pop()
        if path in seen or not path.is_file():
            continue
        seen.add(path)
        for name in INCLUDE.findall(path.read_text(encoding="utf-8", errors="replace")):
            for base in [path.parent, *roots]:
                candidate = (base / name).resolve()
                if candidate.is_file() and candidate.is_relative_to(labs) and candidate.suffix in SUFFIXES:
                    pending.append(candidate)
                    break
    return sorted(seen)


def scan(root: Path) -> tuple[list[Hit], int]:
    hits = []
    files = logic_files(root)
    for path in files:
        hits += scan_text(path.relative_to(root.resolve()).as_posix(),
                          path.read_text(encoding="utf-8", errors="replace"))
    return hits, len(files)


@dataclass(frozen=True)
class Entry:
    path: str
    rule: str
    count: int
    reason: str
    line: int


def parse_allowlist(text: str, name: str = str(ALLOWLIST)) -> tuple[list[Entry], list[str]]:
    entries: list[Entry] = []
    errors: list[str] = []
    seen: set[tuple[str, str]] = set()
    for number, raw in enumerate(text.splitlines(), start=1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        where = f"{name}:{number}"
        parts = line.split(None, 3)
        if len(parts) < 4:
            errors.append(f"{where}: expected `<path> <rule> <count> <reason>`")
            continue
        path, rule, count, reason = parts
        if rule not in RULE_NAMES:
            errors.append(f"{where}: unknown rule `{rule}`; the rules are {', '.join(sorted(RULE_NAMES))}")
        elif not (count.isascii() and count.isdigit()) or int(count) < 1:
            errors.append(f"{where}: the count `{count}` is not a positive number")
        elif (path, rule) in seen:
            errors.append(f"{where}: a second line for `{path}` and `{rule}`; keep one")
        else:
            seen.add((path, rule))
            entries.append(Entry(path, rule, int(count), reason, number))
    return entries, errors


def compare(hits: list[Hit], entries: list[Entry]) -> list[str]:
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
                f"{path}: {have} `{rule}` line(s) in logic, the allowlist has {want}. Logic accesses no "
                f"files ({hints[rule]}).{lines}")
        elif have < want:
            fix = f"lower its count to {have}" if have else "remove the line"
            messages.append(f"{ALLOWLIST}:{entry.line}: `{path}` has {have} `{rule}` line(s), not {want}: {fix}.")
    return messages


def compare_with_base(entries: list[Entry], base_entries: list[Entry], base: str) -> list[str]:
    before = {(entry.path, entry.rule): entry.count for entry in base_entries}
    messages = []
    for entry in entries:
        was = before.get((entry.path, entry.rule), 0)
        if entry.count > was:
            messages.append(
                f"{ALLOWLIST}:{entry.line}: `{entry.path}` `{entry.rule}` counts {entry.count}, and {was} at "
                f"{base}. The allowlist only shrinks: hand the text to the caller instead.")
    return messages


def allowlist_at(root: Path, ref: str) -> str | None:
    if subprocess.run(["git", "-C", str(root), "cat-file", "-e", f"{ref}^{{commit}}"],
                      capture_output=True).returncode != 0:
        raise ValueError(f"`{ref}` is not a commit in this repository")
    shown = subprocess.run(["git", "-C", str(root), "show", f"{ref}:{ALLOWLIST.as_posix()}"],
                           capture_output=True, text=True)
    return shown.stdout if shown.returncode == 0 else None


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--root", type=Path, default=ROOT, help="the repository root (default: this checkout)")
    parser.add_argument("--base", metavar="REF",
                        help="also fail when the allowlist names more than at this commit")
    parser.add_argument("--list", action="store_true",
                        help="print the logic files and every matching line, and exit 0")
    options = parser.parse_args(arguments)
    root = options.root.resolve()

    hits, files = scan(root)
    if options.list:
        for path in logic_files(root):
            print(path.relative_to(root).as_posix())
        print()
        for hit in hits:
            print(f"{hit.path}:{hit.line}: {hit.rule}: {hit.source}")
        return 0

    path = root / ALLOWLIST
    entries, messages = parse_allowlist(path.read_text(encoding="utf-8") if path.is_file() else "")
    messages += logic_sources(root)[1] + compare(hits, entries)
    if options.base:
        try:
            base_text = allowlist_at(root, options.base)
        except (ValueError, OSError) as error:
            print(f"check_logic_io: {error}", file=sys.stderr)
            return 2
        if base_text is None:
            print(f"check_logic_io: no allowlist at {options.base}; it is not compared.")
        else:
            messages += compare_with_base(entries, parse_allowlist(base_text)[0], options.base)

    for message in messages:
        print(message)
    if messages:
        print(f"\ncheck_logic_io: {len(messages)} problem(s) in {files} logic files. "
              "See https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#lab-boundaries.")
        return 1
    print(f"check_logic_io: {files} logic files, {len(hits)} allowlisted line(s), nothing new.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
