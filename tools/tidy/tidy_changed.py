#!/usr/bin/env python3
"""Runs clang-tidy with .clang-tidy's checks on Lab's changed first-party C++ files.

The files are the `.h` and `.cpp` files under labs/, launcher/ and tools/ that differ
between the merge base of --base and the working tree, or every such file with --all.
Each source file runs through clang-tidy with the compile commands of --build, which the
`tidy` preset configures; a header is checked through a source file that includes it, so
it is parsed with that file's include paths and definitions. Any finding is an error. See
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


def run(clang_tidy: str, build: pathlib.Path, root: pathlib.Path, files: Sequence[str], jobs: int) -> int:
    """Runs every file and prints the files with findings; returns their number."""
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        for path, status, output in pool.map(lambda f: tidy(clang_tidy, build, root, f), files):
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
    failed = run(args.clang_tidy, build, root, runs, max(1, args.jobs))
    if failed:
        print(f"tidy_changed: findings in {failed} of {len(runs)} run(s)", file=sys.stderr)
        return 1
    print(f"tidy_changed: {len(runs)} run(s) clean")
    return 0


if __name__ == "__main__":
    sys.exit(main())
