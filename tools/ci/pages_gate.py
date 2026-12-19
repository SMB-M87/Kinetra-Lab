#!/usr/bin/env python3
from __future__ import annotations

import argparse
import os
import subprocess
import sys


def reason_to_skip(sha: str, main_sha: str, attempt: int) -> str | None:
    if attempt != 1:
        return (f"attempt {attempt} of the CI run of {sha[:7]} is a rerun; its first attempt "
                "already published the site")
    if sha != main_sha:
        return (f"the CI run of {sha[:7]} completed after main moved on to {main_sha[:7]}; "
                f"the CI run of {main_sha[:7]} publishes it")
    return None


def main_head(repo: str) -> str:
    done = subprocess.run(["gh", "api", f"repos/{repo}/git/ref/heads/main", "--jq", ".object.sha"],
                          capture_output=True, text=True, check=True)
    return done.stdout.strip()


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(
        description="Decide whether a completed CI run of main publishes the Pages site.")
    parser.add_argument("--repo", required=True)
    parser.add_argument("--sha", required=True)
    parser.add_argument("--attempt", required=True, type=int)
    parser.add_argument("--main-sha")
    args = parser.parse_args(argv)
    try:
        head = args.main_sha or main_head(args.repo)
    except subprocess.CalledProcessError as error:
        print(f"::error title=Main's head not read::{error.stderr.strip()}")
        return 1
    except FileNotFoundError:
        print("::error title=Main's head not read::the gh command is not installed")
        return 1
    reason = reason_to_skip(args.sha, head, args.attempt)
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
