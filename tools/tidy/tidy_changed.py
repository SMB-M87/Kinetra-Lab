#!/usr/bin/env python3
"""Runs clang-tidy with .clang-tidy's checks on Lab's changed first-party C++ files.

The files are the `.h` and `.cpp` files under labs/, launcher/ and tools/ that differ
between the merge base of --base and the working tree, or every such file with --all.
Each source file runs through clang-tidy with the compile commands of --build, which the
`tidy` preset configures; a header is checked through a source file that includes it, so
it is parsed with that file's include paths and definitions. Any finding is an error. With
--sarif, the findings are also written as SARIF, for GitHub's code scanning. See
tools/tidy/README.md.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
from collections.abc import Iterable, Sequence

#: Directories whose C++ is Lab's own; external/ holds Kinetra, which checks its own.
FIRST_PARTY = ("labs/", "launcher/", "tools/")
SUFFIXES = (".h", ".cpp")
#: The outputs of a build statement of build.ninja: what comes before its rule's colon.
BUILD_OUTPUTS = re.compile(r"^build (.*?)(?<!\$): ", re.MULTILINE)
#: A quoted or angled include.
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)
#: A diagnostic line of clang-tidy: `file:line:col: warning: message [check,...]`. With
#: --warnings-as-errors its level reads `error` and the checks end with `-warnings-as-errors`.
FINDING = re.compile(
    r"^(?P<file>.+?):(?P<line>\d+):(?P<column>\d+): (?P<level>warning|error): (?P<message>.*) \[(?P<checks>[^\]]+)\]$",
    re.MULTILINE,
)
SARIF_SCHEMA = "https://json.schemastore.org/sarif-2.1.0.json"


def first_party_cpp(paths: Iterable[str]) -> list[str]:
    """The paths of `paths` that are Lab's own C++ files, sorted and without duplicates."""
    return sorted({p for p in paths if p.startswith(FIRST_PARTY) and p.endswith(SUFFIXES)})


def git(root: pathlib.Path, *args: str) -> str:
    return subprocess.run(["git", "-C", str(root), *args], check=True, capture_output=True, text=True).stdout


def changed_files(root: pathlib.Path, base: str) -> list[str]:
    """Lab's C++ files that differ between the merge base of `base` and HEAD and the
    working tree, and still exist."""
    merge_base = git(root, "merge-base", base, "HEAD").strip()
    names = git(root, "diff", "--no-renames", "--diff-filter=d", "--name-only", merge_base).splitlines()
    names += git(root, "ls-files", "--others", "--exclude-standard").splitlines()
    return first_party_cpp(name for name in names if (root / name).is_file())


def all_files(root: pathlib.Path) -> list[str]:
    """Every tracked C++ file of Lab's own."""
    return first_party_cpp(git(root, "ls-files", *FIRST_PARTY).splitlines())


def generated_headers(build_ninja: str) -> list[str]:
    """The headers that `build_ninja`, the text of a build.ninja, writes: outputs and
    byproducts (implicit outputs, after `|`) such as launcher/preview_pixels.h and
    tools/bench/generated/bench_build_info.h, relative to the build directory."""
    headers = set()
    for outputs in BUILD_OUTPUTS.findall(build_ninja):
        for name in outputs.split():
            name = name.replace("${cmake_ninja_workdir}", "")
            if name.endswith(".h"):
                headers.add(name)
    return sorted(headers)


def compiled_sources(build: pathlib.Path, root: pathlib.Path) -> list[str]:
    """Lab's own source files with a compile command in `build`, relative to `root`."""
    entries = json.loads((build / "compile_commands.json").read_text())
    sources = set()
    for entry in entries:
        path = pathlib.Path(entry["directory"], entry["file"]).resolve()
        try:
            sources.add(path.relative_to(root.resolve()).as_posix())
        except ValueError:
            continue
    return first_party_cpp(sources)


def includes(header: str, source_text: str, source: str) -> bool:
    """Whether `source_text`, the text of `source`, includes `header` (a path from the root):
    by a path that ends the header's, or by its name from the same directory."""
    for name in INCLUDE.findall(source_text):
        if "/" in name and header.endswith("/" + name):
            return True
        if "/" not in name and pathlib.PurePosixPath(source).parent / name == pathlib.PurePosixPath(header):
            return True
    return False


def through_sources(files: Sequence[str], sources: Sequence[str], root: pathlib.Path) -> list[str]:
    """The files to run: each source file of `files` itself, and for each header a source of
    `sources` that includes it, preferring one in the header's own module (its first two
    directories), then the first by name. A header that no source includes runs on its own."""
    texts: dict[str, str] = {}

    def text(source: str) -> str:
        if source not in texts:
            texts[source] = (root / source).read_text(errors="replace")
        return texts[source]

    chosen: list[str] = []
    for path in files:
        if path.endswith(".cpp"):
            chosen.append(path)
            continue
        module = "/".join(path.split("/")[:2]) + "/"
        candidates = [source for source in sources if includes(path, text(source), source)]
        candidates.sort(key=lambda source: (not source.startswith(module), source))
        chosen.append(candidates[0] if candidates else path)
    return list(dict.fromkeys(chosen))


def tidy(clang_tidy: str, build: pathlib.Path, root: pathlib.Path, path: str) -> tuple[str, int, str]:
    """clang-tidy's exit status and output for one file; a finding makes the status nonzero."""
    result = subprocess.run(
        [clang_tidy, "-p", str(build), "--quiet", "--warnings-as-errors=*", str(root / path)],
        capture_output=True,
        text=True,
        cwd=root,
    )
    return path, result.returncode, (result.stdout + result.stderr).strip()


def findings(output: str, root: pathlib.Path) -> list[dict[str, str | int]]:
    """The findings in `output`, clang-tidy's text, in Lab's files: each with its path from
    `root`, line, column, check and message. Notes, and lines in files outside `root`, are left
    out; a finding with several checks keeps the first."""
    found = []
    for match in FINDING.finditer(output):
        path = pathlib.Path(match["file"])
        if path.is_absolute():
            try:
                path = path.resolve().relative_to(root.resolve())
            except ValueError:
                continue
        checks = match["checks"].split(",")
        check = next(c for c in checks if c != "-warnings-as-errors")
        found.append(
            {
                "path": path.as_posix(),
                "line": int(match["line"]),
                "column": int(match["column"]),
                "check": check,
                "message": match["message"],
                # A compile error stays an error; a warning stays one, also when
                # --warnings-as-errors makes it fail the run.
                "level": "error" if match["level"] == "error" and "-warnings-as-errors" not in checks else "warning",
            }
        )
    return found


def check_help(check: str) -> str | None:
    """The documentation page of `check`, such as bugprone-use-after-move; None for the
    compiler's own diagnostics (clang-diagnostic-*), which have none."""
    if check.startswith("clang-diagnostic-") or "-" not in check:
        return None
    group, name = check.split("-", 1)
    if group == "clang":  # clang-analyzer-core.NullDereference
        group, name = "clang-analyzer", check.removeprefix("clang-analyzer-")
    return f"https://clang.llvm.org/extra/clang-tidy/checks/{group}/{name}.html"


def sarif(found: Sequence[dict[str, str | int]]) -> dict:
    """A SARIF 2.1.0 log of `found`, one run of the tool clang-tidy, with each finding once
    (a header's finding repeats in every source that includes it) and paths from the root."""
    unique = sorted({tuple(sorted(f.items())): f for f in found}.values(),
                    key=lambda f: (f["path"], f["line"], f["column"], f["check"]))
    rules = []
    for check in sorted({str(f["check"]) for f in unique}):
        rule: dict = {"id": check, "name": check, "shortDescription": {"text": check}}
        if (help_uri := check_help(check)) is not None:
            rule["helpUri"] = help_uri
        rules.append(rule)
    results = [
        {
            "ruleId": f["check"],
            "level": f["level"],
            "message": {"text": f["message"]},
            "locations": [
                {
                    "physicalLocation": {
                        "artifactLocation": {"uri": f["path"], "uriBaseId": "%SRCROOT%"},
                        "region": {"startLine": f["line"], "startColumn": f["column"]},
                    }
                }
            ],
        }
        for f in unique
    ]
    return {
        "$schema": SARIF_SCHEMA,
        "version": "2.1.0",
        "runs": [
            {
                "tool": {
                    "driver": {
                        "name": "clang-tidy",
                        "informationUri": "https://clang.llvm.org/extra/clang-tidy/",
                        "rules": rules,
                    }
                },
                "results": results,
            }
        ],
    }


def write_sarif(path: pathlib.Path, found: Sequence[dict[str, str | int]]) -> None:
    """Writes the SARIF log of `found` to `path`, creating its directory."""
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(sarif(found), indent=2) + "\n")


def run(clang_tidy: str, build: pathlib.Path, root: pathlib.Path, files: Sequence[str], jobs: int,
        found: list[dict[str, str | int]] | None = None) -> int:
    """Runs every file and prints the files with findings; returns their number. The findings
    are added to `found` when it is given."""
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        for path, status, output in pool.map(lambda f: tidy(clang_tidy, build, root, f), files):
            if found is not None:
                found.extend(findings(output, root))
            if status != 0:
                failed += 1
                print(f"::group::{path}" if os.environ.get("GITHUB_ACTIONS") else f"--- {path}")
                print(output)
                if os.environ.get("GITHUB_ACTIONS"):
                    print("::endgroup::")
            else:
                print(f"clean: {path}")
    return failed


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    which = parser.add_mutually_exclusive_group(required=True)
    which.add_argument("--base", help="check the files changed since the merge base with this commit")
    which.add_argument("--all", action="store_true", help="check every first-party C++ file")
    parser.add_argument("--build", default="build-tidy", help="build directory with compile_commands.json")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1, help="files checked at once")
    parser.add_argument("--clang-tidy", default="clang-tidy", help="the clang-tidy program")
    parser.add_argument("--list", action="store_true", help="print the files that would be checked and exit")
    parser.add_argument("--root", default=None, help="the Lab checkout (default: this script's)")
    parser.add_argument("--sarif", type=pathlib.Path, default=None,
                        help="also write the findings to this SARIF file, an empty one when none")
    args = parser.parse_args(argv)

    root = pathlib.Path(args.root or pathlib.Path(__file__).resolve().parents[2])
    try:
        files = all_files(root) if args.all else changed_files(root, args.base)
    except subprocess.CalledProcessError as error:
        print(f"tidy_changed: git failed: {error.stderr.strip()}", file=sys.stderr)
        return 2
    if args.list:
        print("\n".join(files))
        return 0
    if not files:
        if args.sarif:
            write_sarif(args.sarif, [])
        print("tidy_changed: no first-party C++ file changed")
        return 0

    build = (root / args.build).resolve()
    if not (build / "compile_commands.json").is_file():
        print(f"tidy_changed: {build} has no compile_commands.json; configure it with `cmake --preset tidy`",
              file=sys.stderr)
        return 2
    if shutil.which(args.clang_tidy) is None and not pathlib.Path(args.clang_tidy).is_file():
        print(f"tidy_changed: {args.clang_tidy} not found", file=sys.stderr)
        return 2
    # Generated headers exist only after a build, and the files that include them cannot be
    # parsed without them.
    if (build / "build.ninja").is_file():
        generated = generated_headers((build / "build.ninja").read_text())
        if generated:
            subprocess.run(["cmake", "--build", str(build), "--target", *generated], check=True, capture_output=True)

    runs = through_sources(files, compiled_sources(build, root), root)
    print(f"tidy_changed: {len(files)} changed file(s) through {len(runs)} run(s), {args.jobs} at once")
    found: list[dict[str, str | int]] = []
    failed = run(args.clang_tidy, build, root, runs, max(1, args.jobs), found)
    if args.sarif:
        write_sarif(args.sarif, found)
    if failed:
        print(f"tidy_changed: findings in {failed} of {len(runs)} run(s)", file=sys.stderr)
        return 1
    print(f"tidy_changed: {len(runs)} run(s) clean")
    return 0


if __name__ == "__main__":
    sys.exit(main())
