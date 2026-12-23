from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from test_pages_publication import load, yaml

ROOT = Path(__file__).resolve().parents[3]
VIDEO = ROOT / ".github" / "workflows" / "video.yml"
NEEDS_YAML = unittest.skipIf(yaml is None, "python3-yaml is not installed")
COMMIT = "0123456789abcdef0123456789abcdef01234567"
OTHER = "fedcba9876543210fedcba9876543210fedcba98"

GH = """#!/usr/bin/env python3
import json, os, sys
from pathlib import Path
state = json.loads(Path(os.environ["FAKE_GH"]).read_text())
args = sys.argv[1:]
if args[:2] == ["release", "view"]:
    if args[2] not in state["released"]:
        sys.exit("release not found")
    print("false")
elif args[:2] == ["release", "download"]:
    from fnmatch import fnmatch
    patterns = [args[i + 1] for i, a in enumerate(args) if a == "--pattern"]
    names = [n for n in state["released"].get(args[2], []) if any(fnmatch(n, p) for p in patterns)]
    if not names:
        sys.exit("no assets match the file pattern")
    folder = Path(args[args.index("--dir") + 1])
    folder.mkdir(parents=True, exist_ok=True)
    for name in names:
        (folder / name).write_text(name)
elif args[0] == "api" and args[1].endswith("/releases?per_page=100"):
    print("7" if state["draft"] is not None else "")
elif args[0] == "api" and args[1].endswith("/releases/7"):
    print(state["draft"])
else:
    sys.exit(f"unexpected gh {args}")
"""


def job_step(job: str, start: str) -> dict:
    return next(s for s in load(VIDEO)["jobs"][job]["steps"] if str(s.get("name", "")).startswith(start))


@NEEDS_YAML
class TheSourceOfAVersionsVideo(unittest.TestCase):
    def source(self, version: str, tag: bool = False, released: dict | None = None,
               draft: str | None = None) -> tuple[int, dict[str, str], str, list[str]]:
        with tempfile.TemporaryDirectory() as directory:
            home = Path(directory)
            (home / "tools").symlink_to(ROOT / "tools")
            programs = home / "programs"
            programs.mkdir()
            (programs / "gh").write_text(GH, encoding="utf-8")
            (programs / "gh").chmod(0o755)
            (home / "state").write_text(json.dumps({"released": released or {}, "draft": draft}), encoding="utf-8")
            (home / "output").touch()
            env = dict(os.environ, PATH=f"{programs}:{os.environ['PATH']}", FAKE_GH=str(home / "state"),
                       GH_REPO="owner/repo", GH_TOKEN="none", GITHUB_SHA=COMMIT, VERSION=version,
                       GITHUB_REF_TYPE="tag" if tag else "branch", GITHUB_OUTPUT=str(home / "output"))
            text = ""
            for start in ("Check the version", "Keep the approved video"):
                done = subprocess.run(["bash", "-e", "-o", "pipefail", "-c", job_step("source", start)["run"]], env=env,
                                      cwd=home, capture_output=True, text=True, check=False, timeout=60)
                text += done.stdout
                if done.returncode:
                    break
            output = dict(line.split("=", 1) for line in (home / "output").read_text(encoding="utf-8").splitlines())
            files = sorted(p.name for p in (home / "dist").iterdir()) if (home / "dist").is_dir() else []
            return done.returncode, output, text, files

    def test_a_run_by_hand_for_an_unreleased_version_with_a_film_goes_on_to_render(self) -> None:
        status, output, _, files = self.source("v0.3.0")
        self.assertEqual((status, output, files), (0, {}, []))

    def test_a_version_without_a_film_fails_before_the_render_and_names_the_missing_file(self) -> None:
        for tag in (False, True):
            with self.subTest(tag=tag):
                status, output, text, files = self.source("v9.8.0", tag=tag)
                self.assertNotEqual(status, 0)
                self.assertEqual((output, files), ({}, []))
                self.assertIn("::error", text)
                self.assertIn("v9.8.0 has no video", text)
                self.assertIn("tools/capture/releases/v9_8_0/film.sh", text)

    def test_a_released_version_without_a_video_and_without_a_film_is_an_error_too(self) -> None:
        status, output, text, _ = self.source("v9.8.0", released={"v9.8.0": ["Kinetra-Lab-windows-x64.zip"]})
        self.assertNotEqual(status, 0)
        self.assertEqual(output, {})
        self.assertIn("v9.8.0 has no video", text)

    def test_a_release_with_a_text_but_no_film_is_not_copied(self) -> None:
        status, output, _, _ = self.source("v0.3.0", released={"v0.3.0": ["kinetra-lab-video-title.txt"]})
        self.assertEqual((status, output), (0, {}))

    def test_the_video_of_a_released_version_is_copied_under_its_old_or_its_new_name(self) -> None:
        for name in ("kinetra-lab-tour", "kinetra-lab-video"):
            with self.subTest(name=name):
                assets = [f"{name}.mp4", f"{name}-title.txt", f"{name}-description.txt"]
                status, output, _, files = self.source(
                    "v0.1.0", released={"v0.1.0": [*assets, "Kinetra-Lab-windows-x64.zip"]})
                self.assertEqual((status, output, files), (0, {"copied": "true"}, sorted(assets)))

    def test_a_tag_keeps_the_draft_of_its_own_commit_and_renders_over_that_of_another(self) -> None:
        for section in ("video", "tour"):
            for commit, expected in ((COMMIT, {"kept": "true"}), (OTHER, {})):
                with self.subTest(section=section, commit=commit):
                    draft = f"head\n\n<!-- {section} {commit} -->\nfilm\n<!-- /{section} -->\n"
                    status, output, _, _ = self.source("v0.3.0", tag=True, draft=draft)
                    self.assertEqual((status, output), (0, expected))

    def test_a_tag_of_a_preview_renders_nothing_and_is_no_error(self) -> None:
        status, output, _, files = self.source("v0.3.1", tag=True)
        self.assertEqual((status, output, files), (0, {"preview": "true"}, []))

    def test_what_is_no_version_stops_the_run(self) -> None:
        for wrong in ("", "0.3.0", "v0.3", "../v0.3.0"):
            with self.subTest(wrong=wrong):
                status, output, text, _ = self.source(wrong)
                self.assertNotEqual(status, 0)
                self.assertEqual(output, {})
                self.assertIn("::error title=Not a version", text)


@NEEDS_YAML
class TheDraftOfAVersionsVideo(unittest.TestCase):
    def notes(self, files: dict[str, str], copied: bool = False) -> tuple[str, list[str]]:
        with tempfile.TemporaryDirectory() as directory:
            home = Path(directory)
            release = home / "tools" / "release"
            release.mkdir(parents=True)
            for name, body in (("release_text.sh", "exit 1\n"),
                               ("video_draft.sh", 'cp "$4" "$KEPT/notes"\nshift 4\nprintf "%s\\n" "$@" > "$KEPT/files"\n'
                                                  "echo https://draft\n")):
                (release / name).write_text(f"#!/bin/bash\n{body}", encoding="utf-8")
                (release / name).chmod(0o755)
            (home / "dist").mkdir()
            for name, text in files.items():
                (home / "dist" / name).write_text(text, encoding="utf-8")
            env = dict(os.environ, KEPT=str(home), COPIED="true" if copied else "", VERSION="v0.3.0", GITHUB_SHA=COMMIT,
                       GITHUB_REF_NAME="main", GITHUB_REF_TYPE="branch", GITHUB_STEP_SUMMARY=str(home / "summary"))
            subprocess.run(["bash", "-e", "-o", "pipefail", "-c", job_step("publish", "Add the video")["run"]], env=env,
                           cwd=home, capture_output=True, text=True, check=True, timeout=60)
            return ((home / "notes").read_text(encoding="utf-8"),
                    (home / "files").read_text(encoding="utf-8").splitlines())

    def test_loose_shots_are_called_footage_and_all_go_into_the_draft(self) -> None:
        text, files = self.notes({"stream.mp4": "", "energy.mp4": ""})
        self.assertIn("footage only, not a finished video", text)
        self.assertNotIn("**Title**", text)
        self.assertEqual(files, ["energy.mp4", "stream.mp4"])

    def test_a_finished_video_shows_its_title_and_description_under_either_name(self) -> None:
        for name in ("kinetra-lab-video", "kinetra-lab-tour"):
            with self.subTest(name=name):
                text, files = self.notes({f"{name}.mp4": "", f"{name}-title.txt": "THE TITLE\n",
                                          f"{name}-description.txt": "THE DESCRIPTION\n"}, copied=True)
                self.assertNotIn("footage", text)
                self.assertIn("**Title**\n\n```text\nTHE TITLE\n```", text)
                self.assertIn("**Description**\n\n```text\nTHE DESCRIPTION\n```", text)
                self.assertEqual(len(files), 3)


if __name__ == "__main__":
    unittest.main()
