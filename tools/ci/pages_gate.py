#!/usr/bin/env python3
from __future__ import annotations

import argparse
import http.client
import os
import re
import subprocess
import sys
import urllib.request
from typing import Callable

STAMP = re.compile(r'main at [^>]*/commit/([0-9a-f]{40})"')


def reason_to_skip(sha: str, main_sha: str | None, attempt: int, conclusion: str,
                   shown_instead: Callable[[], str | None]) -> str | None:
    if attempt != 1:
        if conclusion == "success":
            return None
        return (f"attempt {attempt} of the CI run of {sha[:7]} is a rerun that ended as "
                f"{conclusion}, so it brings no newer web build")
    if main_sha is None or sha == main_sha:
        return None
    if conclusion != "success":
        return (f"the CI run of {sha[:7]} ended as {conclusion} after main moved on to "
                f"{main_sha[:7]}, so it brings no newer web build")
    shown = shown_instead()
    if shown:
        return f"the site already shows {shown[:7]}, which is not older than {sha[:7]}"
    return None


def main_head(repo: str) -> str:
    done = subprocess.run(["gh", "api", f"repos/{repo}/git/ref/heads/main", "--jq", ".object.sha"],
                          capture_output=True, text=True, check=True)
    return done.stdout.strip()


def shown_commit(site: str) -> str:
    with urllib.request.urlopen(site, timeout=30) as answer:
        page = answer.read().decode("utf-8", errors="replace")
    stamp = STAMP.search(page)
    if stamp is None:
        raise ValueError(f"{site} names no commit of main")
    return stamp.group(1)


def contains(repo: str, commit: str, ancestor: str) -> bool:
    done = subprocess.run(["gh", "api", f"repos/{repo}/compare/{ancestor}...{commit}",
                           "--jq", ".status"], capture_output=True, text=True, check=True)
    return done.stdout.strip() in ("ahead", "identical")


def shown_at_or_after(repo: str, site: str, sha: str, main_sha: str) -> str | None:
    try:
        shown = shown_commit(site)
        if not contains(repo, main_sha, shown):
            print(f"::warning title=Site shows a commit outside main::{shown[:7]} is not in "
                  f"main's history, so the CI run of {sha[:7]} publishes the site.")
            return None
        return shown if contains(repo, shown, sha) else None
    except (OSError, ValueError, http.client.HTTPException, subprocess.CalledProcessError) as error:
        detail = " ".join(str(getattr(error, "stderr", None) or error).split())
        print(f"::warning title=The site's commit not read::{detail}; the CI run of {sha[:7]} "
              "publishes the site.")
        return None


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(
        description="Decide whether a completed CI run of main publishes the Pages site.")
    parser.add_argument("--repo", required=True)
    parser.add_argument("--sha", required=True)
    parser.add_argument("--attempt", required=True, type=int)
    parser.add_argument("--conclusion", required=True)
    parser.add_argument("--site", required=True)
    parser.add_argument("--main-sha")
    args = parser.parse_args(argv)
    try:
        head = args.main_sha or (main_head(args.repo) if args.attempt == 1 else None)
    except subprocess.CalledProcessError as error:
        print(f"::error title=Main's head not read::{error.stderr.strip()}")
        return 1
    except FileNotFoundError:
        print("::error title=Main's head not read::the gh command is not installed")
        return 1
    reason = reason_to_skip(args.sha, head, args.attempt, args.conclusion,
                            lambda: shown_at_or_after(args.repo, args.site, args.sha, head))
    publish = "false" if reason else "true"
    if reason:
        print(f"::notice title=Site not published by this run::{reason}.")
    output = os.environ.get("GITHUB_OUTPUT")
    if output:
        with open(output, "a", encoding="utf-8") as stream:
            stream.write(f"publish={publish}\n")
    print(f"publish={publish}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
