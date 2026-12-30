from __future__ import annotations

import importlib.util
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

sys.dont_write_bytecode = True

import test_release_shots as release_shots  # noqa: E402
import test_release_story as release_story  # noqa: E402

VERSION = release_story.VERSION
DIRECTOR_PART = "labs/evo/include/evo/film/director.inc"
LABS = {"skate": "film-riders-clip", "reversi-inside": "reversi-inside-clip", "rush": "film-rush-hour-clip",
        "end": "film-end-screen-clip"}
PROGRAMS = {
    "cmake": "exit 0",
    "ctest": 'echo checks >> "$LOG"; exit "${CHECKS:-0}"',
    "ffmpeg": """
        while (($# > 1)); do
            if [[ $1 == -i && -p $2 ]]; then cat "$2" > /dev/null; fi
            shift
        done
        echo film > "$1" """,
    "drawer": """
        case " $* " in
            *" -c "*) exit "${NO_PILLOW:-0}" ;;
            *" pip "*) echo pip >> "$LOG" ;;
            *) echo "draw fifty" >> "$LOG"; echo film > "${@: -1}" ;;
        esac""",
    "build/kinetra_capture": """
        mkdir -p "$1/$2"
        echo "scene $2" >> "$LOG"
        echo 30 > "$1/$2/framerate" """,
    "build/kinetra_evo": """
        patched=bare
        if grep -qs EVO_CAMERA labs/evo/include/evo/film/director.inc; then patched=patched; fi
        previous=
        for word in "$@"; do
            case $previous in
                --save-world) echo world > "$word" ;;
                --record)
                    name=$(basename "$word" .fifo)
                    echo "take $name $patched camera=${EVO_CAMERA:-}" >> "$LOG"
                    echo picture > "$word"
                    if [[ $name == "${HANG:-}" ]]; then sleep 30; fi
                    if [[ $name == "${BREAK:-}" ]]; then exit 1; fi ;;
            esac
            previous=$word
        done
        echo EVO1-code""",
}


@unittest.skipUnless(sys.platform == "linux" and shutil.which("git"), "the footage is filmed on Linux, git patches it")
class Footage(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.home = Path(directory.name).resolve()
        self.repo, self.log = self.home / "repo", self.home / "log"
        self.folder = self.repo / VERSION.relative_to(release_shots.ROOT)
        shutil.copytree(VERSION, self.folder, ignore=shutil.ignore_patterns("__pycache__"))
        director = self.repo / release_shots.DIRECTOR.relative_to(release_shots.ROOT)
        director.parent.mkdir(parents=True)
        shutil.copy(release_shots.DIRECTOR, director)
        for name in re.findall(r"^--- a/(\S+)", director.read_text(encoding="utf-8"), re.M):
            (self.repo / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(release_shots.ROOT / name, self.repo / name)
        subprocess.run(["git", "init", "--quiet", str(self.repo)], check=True, capture_output=True)
        (self.home / "build").mkdir()
        for name, text in PROGRAMS.items():
            program = self.home / name
            program.write_text(f"#!/usr/bin/env bash\nset -eu\n{text}\n", encoding="utf-8")
            program.chmod(0o755)
        self.before = self.sources()

    def sources(self) -> dict[str, bytes]:
        return {str(path.relative_to(self.repo)): path.read_bytes()
                for path in (self.repo / "labs").rglob("*") if path.is_file()}

    def command(self, script: str, *arguments: str, **changed: str) -> dict:
        environment = dict(os.environ, PATH=f"{self.home}{os.pathsep}{os.environ['PATH']}", LOG=str(self.log),
                           KINETRA_FILM_PYTHON=str(self.home / "drawer"), **changed)
        return {"args": ["bash", str(self.folder / script), "build", "out", *arguments], "cwd": self.home,
                "env": environment, "text": True}

    def footage(self, *names: str, script: str = "footage.sh", **changed: str) -> subprocess.CompletedProcess:
        return subprocess.run(**self.command(script, *names, **changed), capture_output=True, timeout=60)

    def told(self) -> list[str]:
        return self.log.read_text(encoding="utf-8").splitlines() if self.log.exists() else []

    def takes(self) -> list[str]:
        return [line.split()[1] for line in self.told() if line.startswith("take ")]

    def films(self) -> set[str]:
        return {path.stem for path in (self.home / "out").glob("*.mp4")}

    def test_named_shots_are_the_only_ones_filmed_each_with_its_own_camera(self):
        done = self.footage("walk", "last")
        self.assertEqual(done.returncode, 0, done.stderr)
        walk = release_story.script()["camera"]["walk"][0]
        self.assertEqual(self.told(), ["checks", f"take walk patched camera={walk}", "take last patched camera="])
        self.assertEqual(self.films(), {"walk", "last"})
        self.assertEqual(self.sources(), self.before)

    def test_without_names_every_shot_of_the_list_is_filmed(self):
        done = self.footage()
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual(self.films(), {*release_story.script()["take"], "fifty", "catch"})
        self.assertEqual(self.sources(), self.before)

    def test_a_shot_that_is_drawn_or_captured_needs_no_take_of_the_game(self):
        done = self.footage("fifty", "catch")
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual(self.told(), ["checks", "draw fifty", "scene evo-catch-clip"])
        self.assertEqual(self.films(), {"fifty", "catch"})

    def test_shots_without_a_take_leave_the_game_alone(self):
        (self.folder / "camera.patch").write_text("no patch", encoding="utf-8")
        done = self.footage("catch", "fifty")
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual(self.films(), {"fifty", "catch"})
        self.assertNotEqual(self.footage("fifty", "walk").returncode, 0)

    def test_a_failed_check_of_the_story_stops_before_anything_is_filmed(self):
        self.assertNotEqual(self.footage(CHECKS="1").returncode, 0)
        self.assertEqual(self.told(), ["checks"])
        self.assertEqual(self.films(), set())
        self.assertEqual(self.sources(), self.before)

    def test_without_pillow_the_drawing_is_refused_and_the_takes_still_film(self):
        done = self.footage("walk", "fifty", NO_PILLOW="1")
        self.assertNotEqual(done.returncode, 0)
        self.assertIn("Pillow", done.stderr)
        self.assertEqual(self.told(), [])
        self.assertEqual(self.footage("walk", NO_PILLOW="1").returncode, 0)
        self.assertEqual(self.films(), {"walk"})

    def test_a_take_that_breaks_ends_the_filming_and_leaves_the_game_as_it_was(self):
        self.assertNotEqual(self.footage("founder", "night", "walk", BREAK="night").returncode, 0)
        self.assertEqual(self.takes(), ["founder", "night"])
        self.assertEqual(self.sources(), self.before)

    def test_a_camera_patch_that_no_longer_fits_leaves_the_game_as_it_was(self):
        camera = self.folder / "camera.patch"
        text = camera.read_text(encoding="utf-8")
        self.assertIn("\n     Application &app_;\n", text)
        camera.write_text(text.replace("\n     Application &app_;\n", "\n     Application &gone_;\n"), encoding="utf-8")
        self.assertNotEqual(self.footage("walk").returncode, 0)
        self.assertEqual(self.takes(), [])
        self.assertEqual(self.sources(), self.before)

    def test_filming_that_is_interrupted_leaves_the_game_as_it_was(self):
        running = subprocess.Popen(**self.command("footage.sh", "walk", HANG="walk"), stdout=subprocess.DEVNULL,
                                   stderr=subprocess.DEVNULL, start_new_session=True)
        try:
            end = time.monotonic() + 30
            while not self.takes() and time.monotonic() < end:
                time.sleep(0.02)
            self.assertEqual(self.takes(), ["walk"])
            self.assertNotEqual(self.sources(), self.before)
            os.killpg(running.pid, signal.SIGINT)
            self.assertNotEqual(running.wait(timeout=20), 0)
        finally:
            if running.poll() is None:
                os.killpg(running.pid, signal.SIGKILL)
                running.wait()
        self.assertEqual(self.sources(), self.before)

    def test_a_name_that_is_no_shot_is_an_error_that_names_it(self):
        done = self.footage("walk", "wlak")
        self.assertNotEqual(done.returncode, 0)
        self.assertIn("wlak", done.stderr)
        self.assertEqual(self.sources(), self.before)

    def test_a_name_that_is_no_shot_is_told_before_anything_runs_also_beside_an_old_film_of_that_name(self):
        (self.home / "out").mkdir()
        (self.home / "out" / "wlak.mp4").write_text("old", encoding="utf-8")
        for names in (("walk", "wlak"), ("fifty", "wlak"), ("walk last",)):
            with self.subTest(names=names):
                done = self.footage(*names)
                self.assertNotEqual(done.returncode, 0)
                self.assertIn(names[-1], done.stderr)
                self.assertEqual(self.told(), [])
        self.assertEqual(self.films(), {"wlak"})

    def test_without_the_font_the_drawing_is_refused_before_anything_runs_and_the_takes_still_film(self):
        (self.home / "drawer").write_text('#!/usr/bin/env bash\n[[ $* != *truetype* ]]\n', encoding="utf-8")
        done = self.footage("walk", "fifty")
        self.assertNotEqual(done.returncode, 0)
        self.assertIn("fonts-inter", done.stderr)
        self.assertEqual(self.told(), [])
        self.assertEqual(self.footage("walk").returncode, 0)
        self.assertEqual(self.films(), {"walk"})

    def test_footage_and_reversi_bring_all_loose_shots_to_the_output(self):
        for script in ("footage.sh", "reversi.sh"):
            done = self.footage(script=script)
            self.assertEqual(done.returncode, 0, done.stderr)
        reversi = {f"reversi-{name}" for name in ("turn", "take-back", "inside", "ladder", "look-back")}
        self.assertEqual(self.films(), {*release_story.script()["take"], "fifty", "catch", *reversi})
        self.assertEqual(self.sources(), self.before)

    def test_the_other_labs_are_filmed_by_name_or_all_and_leave_the_game_alone(self):
        self.assertEqual(self.footage("rush", script="labs.sh").returncode, 0)
        self.assertEqual(self.told(), ["scene film-rush-hour-clip"])
        self.assertEqual(self.films(), {"rush"})
        done = self.footage(script="labs.sh")
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual(self.told()[1:], [f"scene {scene}" for scene in LABS.values()])
        self.assertEqual(self.films(), set(LABS))
        self.assertEqual(self.sources(), self.before)

    def test_another_lab_that_is_no_shot_or_breaks_off_leaves_no_film(self):
        done = self.footage("rush", "rsuh", script="labs.sh")
        self.assertNotEqual(done.returncode, 0)
        self.assertIn("rsuh", done.stderr)
        self.assertEqual(self.told(), [])
        self.assertEqual(self.footage("rush", script="labs.sh").returncode, 0)
        ffmpeg = self.home / "ffmpeg"
        ffmpeg.write_text(ffmpeg.read_text(encoding="utf-8") + "exit 1\n", encoding="utf-8")
        self.assertNotEqual(self.footage("rush", script="labs.sh").returncode, 0)
        self.assertEqual(self.films(), set())

    def voice(self) -> Path:
        python = self.home / "voice" / "venv" / "bin" / "python"
        python.parent.mkdir(parents=True)
        python.write_text(f"""#!/usr/bin/env bash
set -eu
case "$*" in
    *script.py) exec "{sys.executable}" "$@" ;;
    *cut.py)
        echo "cut $(cd "$KINETRA_FILM_WORK" && echo *.mp4)" >> "$LOG"
        echo film > "$KINETRA_FILM_OUTPUT/kinetra-lab-video.mp4" ;;
    *) exec "{self.home / 'drawer'}" "$@" ;;
esac
""", encoding="utf-8")
        python.chmod(0o755)
        for name in ("kokoro-v1.0.onnx", "voices-v1.0.bin"):
            (self.home / "voice" / name).touch()
        return self.home / "voice"

    def test_the_film_films_the_takes_it_misses_and_cuts_the_video_from_all_of_them(self):
        named = subprocess.run([sys.executable, "-B", str(VERSION / "script.py")], check=True, capture_output=True,
                               text=True).stdout.split()
        self.voice()
        kept = self.home / "kept"
        kept.mkdir()
        for name in set(named) - {"night", "skate"}:
            (kept / f"{name}.mp4").touch()
        done = self.footage("voice", script="film.sh", KINETRA_FILM_WORK=str(kept))
        self.assertEqual(done.returncode, 0, done.stderr)
        told = self.told()
        self.assertEqual(told[0], "pip", "the drawing's Pillow goes where the voice lives")
        self.assertEqual(self.takes(), ["night"])
        self.assertIn("scene film-riders-clip", told)
        self.assertEqual(told[-1].split(), ["cut", *sorted(f"{name}.mp4" for name in named)])
        self.assertEqual(self.films(), {"kinetra-lab-video"})
        self.assertEqual(self.sources(), self.before)

    def test_the_film_draws_the_family_tree_it_misses_and_keeps_none_that_breaks_off(self):
        named = subprocess.run([sys.executable, "-B", str(VERSION / "script.py")], check=True, capture_output=True,
                               text=True).stdout.split()
        self.voice()
        kept = self.home / "kept"
        kept.mkdir()
        for name in set(named) - {"tree"}:
            (kept / f"{name}.mp4").touch()
        drawer = self.home / "drawer"
        works = drawer.read_text(encoding="utf-8")
        drawer.write_text(works.replace("echo film >", "exit 1; echo film >"), encoding="utf-8")
        broken = self.footage("voice", script="film.sh", KINETRA_FILM_WORK=str(kept))
        self.assertNotEqual(broken.returncode, 0)
        self.assertFalse((kept / "tree.mp4").exists())
        drawer.write_text(works, encoding="utf-8")
        done = self.footage("voice", script="film.sh", KINETRA_FILM_WORK=str(kept))
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertTrue((kept / "tree.mp4").exists())
        self.assertEqual(self.takes(), [])

    def test_a_lab_that_breaks_off_keeps_the_films_before_it_and_only_the_rest_is_filmed_again(self):
        named = subprocess.run([sys.executable, "-B", str(VERSION / "script.py")], check=True, capture_output=True,
                               text=True).stdout.split()
        self.voice()
        kept = self.home / "kept"
        kept.mkdir()
        for name in set(named) - set(LABS):
            (kept / f"{name}.mp4").touch()
        capture = self.home / "build/kinetra_capture"
        works = capture.read_text(encoding="utf-8")
        capture.write_text(works + f"[[ $2 != {LABS['rush']} ]]\n", encoding="utf-8")
        broken = self.footage("voice", script="film.sh", KINETRA_FILM_WORK=str(kept))
        self.assertNotEqual(broken.returncode, 0)
        self.assertEqual({name for name in LABS if (kept / f"{name}.mp4").exists()}, {"skate", "reversi-inside"})
        self.assertFalse(any(line.startswith("cut") for line in self.told()), "no video without all of its takes")
        capture.write_text(works, encoding="utf-8")
        self.log.unlink()
        done = self.footage("voice", script="film.sh", KINETRA_FILM_WORK=str(kept))
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual([line for line in self.told() if line.startswith("scene ")],
                         [f"scene {LABS['rush']}", f"scene {LABS['end']}"])
        self.assertEqual(self.told()[-1].split(), ["cut", *sorted(f"{name}.mp4" for name in named)])

    def test_a_film_whose_takes_are_all_kept_films_nothing_and_cuts(self):
        self.voice()
        kept = self.home / "kept"
        kept.mkdir()
        for name in {*release_story.script()["take"], "fifty", "catch", "tree", *LABS}:
            (kept / f"{name}.mp4").touch()
        done = self.footage("voice", script="film.sh", KINETRA_FILM_WORK=str(kept))
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual([line.split()[0] for line in self.told()], ["pip", "cut"])

    def test_a_take_that_broke_off_is_filmed_again_by_the_next_film(self):
        self.voice()
        (self.home / "ffmpeg").write_text("""#!/usr/bin/env bash
trap 'exit 255' TERM
echo film > "${@: -1}"
while (($# > 1)); do
    if [[ $1 == -i && -p $2 ]]; then cat "$2" > /dev/null; fi
    shift
done
""", encoding="utf-8")
        kept = {"KINETRA_FILM_WORK": str(self.home / "kept")}
        self.assertNotEqual(self.footage("voice", script="film.sh", BREAK="night", **kept).returncode, 0)
        self.assertEqual(self.takes(), ["founder", "night"])
        done = self.footage("voice", script="film.sh", **kept)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual(self.takes()[2:4], ["night", "village"])

    def test_a_shot_that_breaks_off_leaves_no_film_not_even_the_one_from_before(self):
        for shot, program in (("walk", "ffmpeg"), ("catch", "ffmpeg"), ("fifty", "drawer")):
            with self.subTest(shot=shot):
                whole = (self.home / program).read_text(encoding="utf-8")
                self.assertEqual(self.footage(shot).returncode, 0)
                self.assertEqual(self.films(), {shot})
                (self.home / program).write_text(whole + "[[ ${@: -1} != *.mp4* ]]\n", encoding="utf-8")
                self.assertNotEqual(self.footage(shot).returncode, 0)
                self.assertEqual(self.films(), set())
                (self.home / program).write_text(whole, encoding="utf-8")

    def test_a_film_without_the_voices_model_stops_before_anything_is_filmed(self):
        (self.voice() / "kokoro-v1.0.onnx").unlink()
        done = self.footage("voice", script="film.sh")
        self.assertNotEqual(done.returncode, 0)
        self.assertIn("kokoro-v1.0.onnx", done.stderr)
        self.assertIn("setup_voice.sh", done.stderr)
        self.assertEqual(self.told(), [])


@unittest.skipUnless(shutil.which("git") and release_shots.COMPILER, "git applies the patches, a compiler reads them")
class CameraCompiles(unittest.TestCase):
    def test_evo_compiles_with_the_director_and_this_versions_camera(self):
        root = release_shots.ROOT
        includes = ["external/Kinetra/include", "launcher/include"]
        includes += [f"labs/{lab}/include" for lab in ("shared", "demo", "dotio", "i4sim", "reversi")]
        with tempfile.TemporaryDirectory() as directory:
            evo = Path(directory) / "labs" / "evo"
            for part in ("include", "src"):
                shutil.copytree(root / "labs" / "evo" / part, evo / part)
            for patch in (release_shots.DIRECTOR, release_story.CAMERA):
                subprocess.run(["git", "apply", str(patch)], cwd=directory, check=True, capture_output=True,
                               env=dict(os.environ, GIT_CEILING_DIRECTORIES=str(Path(directory).parent)))
            done = subprocess.run([release_shots.COMPILER, "-std=gnu++20", "-fsyntax-only", "-DEVO_RUNTIME",
                                   f"-I{evo / 'include'}", *(f"-I{root / path}" for path in includes),
                                   str(evo / "src/presentation/recording.cpp")], capture_output=True, text=True)
        self.assertEqual(done.returncode, 0, done.stderr[:3000])


class FamilyTree(unittest.TestCase):
    def setUp(self):
        pillow = mock.MagicMock()
        names = {"PIL": pillow, "PIL.Image": pillow.Image, "PIL.ImageDraw": pillow.ImageDraw,
                 "PIL.ImageFont": pillow.ImageFont}
        with mock.patch.dict(sys.modules, names), mock.patch.object(sys, "path", [str(VERSION), *sys.path]):
            for name in ("fifty", "tree"):
                sys.modules.pop(name, None)
            self.tree = importlib.import_module("tree")
        self.pen = pillow.ImageDraw.Draw.return_value
        self.told = json.loads((VERSION / "tree.json").read_text(encoding="utf-8"))

    def drawn(self, now: float) -> tuple[int, list[str]]:
        self.pen.reset_mock()
        self.tree.Drawing(self.tree.Tree(self.told)).frame(now)
        return self.pen.line.call_count, [call.args[1] for call in self.pen.text.call_args_list]

    def test_fifty_seven_living_climb_by_older_parents_to_one_founder(self):
        rows = {row["id"]: row for row in self.told["creatures"]}
        founder = self.told["founder"]
        living = [name for name, row in rows.items() if row["lives"]]
        self.assertEqual((len(living), founder in living), (57, False))
        met = set()
        for name in living:
            while name != founder:
                met.add(name)
                self.assertGreater(rows[name]["born"], rows[rows[name]["parent"]]["born"])
                name = rows[name]["parent"]
        self.assertEqual(met | {founder}, set(rows), "nobody stands in the drawing whose line died out")

    def test_every_dot_and_line_stands_in_the_picture_and_no_two_living_share_a_place(self):
        tree = self.tree.Tree(self.told)
        self.assertEqual(sorted(tree.slot.values()), list(range(57)))
        lines = tree.lines()
        self.assertEqual(len(lines), 57 + len(tree.born) - 1)
        for low, high in lines:
            self.assertGreaterEqual(low[1], high[1])
            for x, y in (low, high):
                self.assertTrue(self.tree.LEFT <= x <= self.tree.RIGHT and self.tree.TOP <= y <= self.tree.BOTTOM)

    def test_the_lines_climb_until_they_meet_and_only_then_the_founder_is_named(self):
        counts = [self.drawn(now)[0] for now in (0.5, 2.0, 3.0, 4.0, self.tree.MET)]
        self.assertEqual(counts, sorted(set(counts)))
        self.assertEqual((counts[0], counts[-1]), (0, len(self.tree.Tree(self.told).lines())))
        self.assertEqual(self.drawn(self.tree.MET - 0.2)[1], [])
        self.assertEqual(self.drawn(self.tree.MET + 0.5)[1], ["GRAZER 942"])

    def scene(self) -> dict:
        with mock.patch.object(sys, "path", [str(VERSION), *sys.path]):
            return next(part for part in importlib.import_module("script").SCENES if part["take"] == "tree")

    def test_every_living_dot_reaches_the_founder_along_the_lines(self):
        tree = self.tree.Tree(self.told)
        up = dict(tree.lines())
        self.assertEqual(len(up), len(tree.lines()), "one line up from each place")
        top = (tree.x[self.told["founder"]], self.tree.TOP)
        dots = [place for place in up if place not in set(up.values()) and place[1] == self.tree.BOTTOM]
        self.assertEqual(len(dots), 57)
        for place in dots:
            for _ in up:
                if place == top:
                    break
                place = up[place]
            self.assertEqual(place, top)

    def test_the_living_of_one_parent_stand_together_so_that_no_two_families_mix(self):
        tree = self.tree.Tree(self.told)
        parents = {row["id"]: row["parent"] for row in self.told["creatures"]}
        slots: dict[int, list[int]] = {name: [] for name in parents}
        for name, slot in tree.slot.items():
            while name in parents:
                slots[name].append(slot)
                name = parents[name]
        for name, held in slots.items():
            self.assertEqual(max(held) - min(held) + 1, len(held), f"the family of {name}")

    def test_the_voice_names_the_one_they_come_from_when_the_drawing_shows_it(self):
        scene = self.scene()
        question, answer = scene["lines"]
        shown = answer["at"] / release_story.PICTURES
        self.assertEqual(self.drawn(question["seen"][1] / release_story.PICTURES)[1], [])
        self.assertEqual(self.drawn(shown)[1], [f"GRAZER {self.told['founder']}"])
        self.drawn(shown)
        self.assertIn(self.tree.LINE, {call.kwargs["fill"] for call in self.pen.line.call_args_list},
                      "the light still has its way to go")
        self.drawn(answer["seen"][1] / release_story.PICTURES)
        self.assertEqual({call.kwargs["fill"] for call in self.pen.line.call_args_list}, {self.tree.LIT},
                         "in the end the light has reached all of them")

    def test_the_drawing_lasts_as_long_as_the_film_cuts_from_it(self):
        with mock.patch.object(self.tree, "encode") as encode, mock.patch.object(sys, "argv", ["tree.py", "tree.mp4"]):
            self.tree.main()
        (_, seconds, output), _ = encode.call_args
        self.assertEqual(output, Path("tree.mp4"))
        self.assertGreater(seconds * release_story.PICTURES, max(cut[1] for cut in self.scene()["cuts"]))


class FiftyFamilies(unittest.TestCase):
    def setUp(self):
        pillow = mock.MagicMock()
        names = {"PIL": pillow, "PIL.Image": pillow.Image, "PIL.ImageDraw": pillow.ImageDraw,
                 "PIL.ImageFont": pillow.ImageFont}
        spec = importlib.util.spec_from_file_location("fifty", VERSION / "fifty.py")
        self.fifty = importlib.util.module_from_spec(spec)
        with mock.patch.dict(sys.modules, names):
            spec.loader.exec_module(self.fifty)
        self.pen = pillow.ImageDraw.Draw.return_value
        self.rows = json.loads((VERSION / "fifty.json").read_text(encoding="utf-8"))

    def drawn(self, now: float, rows: dict | None = None) -> tuple[int, list[str], bool]:
        self.pen.reset_mock()
        self.fifty.Drawing(rows or self.rows).frame(now)
        shapes = [call.args[0] for call in self.pen.ellipse.call_args_list + self.pen.rectangle.call_args_list]
        river = any(shape[0] >= self.fifty.RIVER_X * self.fifty.SMOOTH for shape in shapes)
        return self.pen.polygon.call_count, [call.args[1] for call in self.pen.text.call_args_list], river

    def test_families_light_up_in_the_order_of_their_measured_ticks(self):
        self.assertEqual(self.fifty.moments([30, None, 10, 20], (1.0, 3.0)), [3.0, None, 1.0, 2.0])
        self.assertEqual(self.fifty.moments([None, 500], (1.0, 3.0)), [None, 1.0])
        self.assertEqual(self.fifty.moments([None, None], (1.0, 3.0)), [None, None])

    def test_every_family_starts_then_finds_fire_then_builds(self):
        for start, families in self.fifty.Drawing(self.rows).families.items():
            self.assertEqual(len({place for place, *_ in families}), 50)
            left, top, right, bottom = self.fifty.FIELDS[start]
            for index, ((x, y), founded, lit, housed) in enumerate(families):
                with self.subTest(start=start, seed=index + 1):
                    self.assertTrue(left < x < right and top < y < bottom)
                    self.assertLess(founded, lit)
                    if housed is not None:
                        self.assertLess(lit, housed)

    def test_the_drawing_ends_with_forty_seven_and_three_houses_and_a_river(self):
        self.assertEqual(self.drawn(8.5), (0, [], False))
        self.assertEqual(self.drawn(19.0), (50, ["47", "3"], False))
        self.assertEqual(self.drawn(self.fifty.SECONDS - 1 / self.fifty.RATE), (50, ["47", "3"], True))

    def test_the_count_over_a_field_is_the_houses_in_it(self):
        for now in (10.7, 11.3, 12.0, 12.35):
            houses, counts, _ = self.drawn(now)
            with self.subTest(now=now):
                self.assertGreater(houses, 0)
                self.assertEqual(sum(int(count) for count in counts), houses)

    def test_a_start_without_a_house_shows_no_number(self):
        rows = dict(self.rows, rift=[dict(row, hut=None) for row in self.rows["rift"]])
        self.assertEqual(self.drawn(19.0, rows)[:2], (47, ["47"]))


if __name__ == "__main__":
    unittest.main()
