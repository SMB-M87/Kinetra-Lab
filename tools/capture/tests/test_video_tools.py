from __future__ import annotations

import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
CAPTURE = ROOT / "tools" / "capture"
SCRIPT = CAPTURE / "capture_video.sh"
sys.path.insert(0, str(ROOT / "tools" / "release"))

import video_draft  # noqa: E402


def run(script: Path, *arguments: str, path: str | None = None) -> tuple[int, str, str]:
    environment = dict(os.environ, **({"PATH": path} if path else {}))
    done = subprocess.run(["bash", str(script), *arguments], capture_output=True, text=True, env=environment, timeout=60)
    return done.returncode, done.stdout, done.stderr


class CheckTests(unittest.TestCase):
    def test_every_version_folder_can_be_filmed(self):
        folders = sorted(folder for folder in (CAPTURE / "releases").iterdir() if folder.is_dir())
        self.assertGreaterEqual(len(folders), 2)
        for folder in folders:
            with self.subTest(folder=folder.name):
                self.assertEqual(run(SCRIPT, "--check", folder.name.replace("_", ".")), (0, "", ""))

    def test_a_version_without_a_folder_says_so_in_one_line_and_renders_nothing(self):
        for arguments in (["--check", "v9.8.7"], ["v9.8.7"]):
            with self.subTest(arguments=arguments), tempfile.TemporaryDirectory() as directory:
                output = Path(directory) / "video"
                status, out, err = run(SCRIPT, *arguments, *([directory, str(output)] if len(arguments) == 1 else []))
                self.assertEqual((status, out), (1, ""))
                self.assertEqual(err, "capture_video: v9.8.7 has no video: tools/capture/releases/v9_8_7/film.sh does not exist\n")
                self.assertFalse(output.exists())

    def test_what_is_no_version_is_rejected(self):
        for wrong in ("", "0.3.0", "v0.3", "v0_3_0", "../v0.3.0", "--version"):
            with self.subTest(wrong=wrong):
                status, _, err = run(SCRIPT, "--check", wrong)
                self.assertEqual(status, 2)
                self.assertIn("is not a version such as v0.3.0", err)
        self.assertEqual(run(SCRIPT)[0], 2)


class FilmTests(unittest.TestCase):
    def film(self, lines: str, left_over: str | None = None) -> tuple[int, str, str, list[str]]:
        with tempfile.TemporaryDirectory() as directory:
            capture = Path(directory) / "tools" / "capture"
            film = capture / "releases" / "v1_2_0" / "film.sh"
            film.parent.mkdir(parents=True)
            film.write_text(lines, encoding="utf-8")
            shutil.copy(SCRIPT, capture)
            programs, build, output = (Path(directory) / name for name in ("programs", "build", "out"))
            programs.mkdir()
            build.mkdir()
            if left_over:
                output.mkdir()
                (output / left_over).write_text("an earlier render", encoding="utf-8")
            (programs / "ffmpeg").write_text("#!/bin/sh\n", encoding="utf-8")
            (programs / "ffmpeg").chmod(0o755)
            status, out, err = run(capture / "capture_video.sh", "v1.2.0", str(build), str(output), "voice",
                                   path=f"{programs}{os.pathsep}{os.environ['PATH']}")
            return status, out, err, sorted(file.name for file in output.iterdir())

    def test_a_versions_film_gets_the_build_the_output_and_the_voice(self):
        status, out, err, files = self.film('echo "$#" "$(basename "$1")" "$(basename "$2")" "$3"\ntouch "$2/shot.mp4"\n')
        self.assertEqual((status, out, err, files), (0, "3 build out voice\n", "", ["shot.mp4"]))

    def test_a_film_that_writes_no_video_or_fails_is_an_error(self):
        status, _, err, files = self.film("true\n")
        self.assertEqual((status, files), (1, []))
        self.assertIn("wrote no video", err)
        self.assertEqual(self.film("exit 3\n")[0], 3)

    def test_a_video_left_by_an_earlier_run_does_not_pass_for_the_one_this_film_did_not_write(self):
        status, _, err, _ = self.film("true\n", left_over="kinetra-lab-video.mp4")
        self.assertEqual(status, 1)
        self.assertIn("wrote no video", err)


class DraftTests(unittest.TestCase):
    def test_a_section_replaces_itself_and_keeps_the_other(self):
        body = video_draft.splice("", "v0.3.0", "video", "aaa", "first")
        body = video_draft.splice(body, "v0.3.0", "shorts", "bbb", "cuts")
        body = video_draft.splice(body, "v0.3.0", "video", "ccc", "second")
        self.assertEqual(video_draft.sections(body), {"video": ("ccc", "second"), "shorts": ("bbb", "cuts")})
        self.assertNotIn("first", body)

    def test_a_draft_that_calls_the_video_a_tour_keeps_it_under_the_new_name(self):
        old = "head\n\n<!-- tour aaa -->\nthe film\n<!-- /tour -->\n\n<!-- shorts bbb -->\ncuts\n<!-- /shorts -->\n"
        self.assertEqual(video_draft.sections(old)["video"], ("aaa", "the film"))
        body = video_draft.splice(old, "v0.2.0", "shorts", "ccc", "new cuts")
        self.assertEqual(video_draft.sections(body), {"video": ("aaa", "the film"), "shorts": ("ccc", "new cuts")})
        self.assertNotIn("tour", body)

    def test_a_new_video_takes_the_place_of_the_old_named_section(self):
        old = "head\n\n<!-- tour aaa -->\nthe film\n<!-- /tour -->\n\n<!-- shorts bbb -->\ncuts\n<!-- /shorts -->\n"
        body = video_draft.splice(old, "v0.2.0", "video", "ddd", "a new film")
        self.assertEqual(video_draft.sections(body), {"video": ("ddd", "a new film"), "shorts": ("bbb", "cuts")})
        self.assertNotIn("the film", body)

    def test_a_section_outside_the_two_is_refused(self):
        with self.assertRaises(SystemExit):
            video_draft.splice("", "v0.3.0", "tour", "aaa", "text")


if __name__ == "__main__":
    unittest.main()
