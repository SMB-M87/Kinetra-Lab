from __future__ import annotations

import importlib
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
import wave
from pathlib import Path
from unittest import mock

sys.dont_write_bytecode = True

import test_release_shots as release_shots  # noqa: E402
import test_release_story as release_story  # noqa: E402

VERSION = release_shots.RELEASES / "v0_3_0"
sys.path.insert(0, str(VERSION))

import script  # noqa: E402
import timing  # noqa: E402

LETTERS_PER_SECOND = 17
OWN_LENGTHS = {"fifty": 750, "catch": 720, "skate": 415, "reversi-inside": 435, "rush": 210, "end": 240, "tree": 270}
DRAWN = {"fifty", "tree"}
LIFE_SECONDS = 90
WIDTH, HEIGHT = 240, 300
PICTURE = WIDTH * HEIGHT * 3
FFMPEG = f"""#!/usr/bin/env bash
set -eu
input=
target=${{@: -1}}
while (($#)); do
    case $1 in
        -i) [[ -n $input ]] || input=$2 ;;
        select=*) start=${{1##*,}}; start=${{start%)}} ;;
    esac
    shift
done
case $input in
    *endless.mp4) echo $$ > "$input.pid"; exec yes ;;
    -) cat > "$target" ;;
    *) if [[ $target == - ]]; then tail -c +$((start * {PICTURE} + 1)) "$input"; else cp "$input" "$target"; fi ;;
esac
"""


def spoken_for(text: str) -> float:
    return len(text) / LETTERS_PER_SECOND


def said(number: int) -> str:
    ones = ("zero one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen "
            "seventeen eighteen nineteen").split()
    tens = "twenty thirty forty fifty sixty seventy eighty ninety".split()
    if number >= 100:
        rest = f" and {said(number % 100)}" if number % 100 else ""
        return f"{ones[number // 100]} hundred{rest}"
    if number < 20:
        return ones[number]
    return tens[number // 10 - 2] + (f"-{ones[number % 10]}" if number % 10 else "")


def lengths() -> dict[str, int]:
    takes, _ = release_shots.shots(VERSION / "shoot.sh")
    return OWN_LENGTHS | {name: int(release_shots.spec_of(spec)["frames"]) + 1 for name, spec, _ in takes}


def scene(**changes) -> dict:
    return dict(dict(id="one", take="take", cuts=[(10, 99)], tail=0.2,
                     lines=[dict(text="A fire.", pause=0.5, seen=(10, 99))]), **changes)


class Timing(unittest.TestCase):
    def test_a_cut_drops_or_repeats_pictures_by_its_pace(self):
        self.assertEqual(timing.pictures([(1, 3), (10, 14, 2), (20, 21, 0.5)]), [1, 2, 3, 10, 12, 14, 20, 20, 21])

    def test_a_line_waits_for_its_picture_and_the_next_one_for_its_silence(self):
        lines = [dict(text="A fire.", at=40, seen=(40, 99)), dict(text="Gone.", pause=0.5, seen=(40, 99))]
        placed = timing.placed(scene(lines=lines), lambda text: 0.4)
        self.assertEqual([round(line["start"], 6) for line in placed["lines"]], [1.0, 1.9])
        self.assertEqual([(line["first"], line["last"]) for line in placed["lines"]], [(40, 52), (67, 79)])
        self.assertEqual(placed["frames"], 75)

    def test_a_line_that_leaves_its_pictures_stops_the_cut_and_says_where(self):
        late = [dict(text="A fire.", at=40, seen=(20, 45))]
        with self.assertRaisesRegex(timing.TimingError, "over pictures 40 to 52, .* seen from 20 to 45"):
            timing.placed(scene(lines=late), lambda text: 0.4)
        with self.assertRaisesRegex(timing.TimingError, "ends 25 pictures after the cut"):
            timing.placed(scene(), lambda text: 3.3)
        with self.assertRaisesRegex(timing.TimingError, "no picture 120"):
            timing.placed(scene(lines=[dict(text="A fire.", at=120, seen=(10, 130))]), lambda text: 0.4)

    def test_scenes_follow_each_other_and_black_comes_after_the_picture(self):
        first, second = timing.film([scene(black=1), scene()], lambda text: 0.4)
        self.assertEqual((first["frames"], len(first["pictures"]), second["at"]), (63, 33, 63))

    def test_a_line_may_end_on_the_last_picture_it_speaks_of_and_not_one_later(self):
        def last(seconds: float, **changes) -> int:
            line = dict(dict(text="A fire.", pause=0, seen=(0, 29)), **changes)
            return timing.placed(scene(cuts=[(0, 29)], lines=[line]), lambda text: seconds)["lines"][0]["last"]

        self.assertEqual(last(29 / 30), 29)
        with self.assertRaisesRegex(timing.TimingError, "ends 1 pictures after the cut"):
            last(30 / 30)
        self.assertEqual(last(20 / 30, seen=(0, 20)), 20)
        with self.assertRaisesRegex(timing.TimingError, "seen from 0 to 20"):
            last(21 / 30, seen=(0, 20))
        with self.assertRaisesRegex(timing.TimingError, "seen from 1 to 29"):
            last(20 / 30, seen=(1, 29))

    def test_a_line_waits_for_the_next_picture_shown_and_never_speaks_through_the_one_before(self):
        lines = [dict(text="A fire.", at=13, seen=(10, 99)), dict(text="Gone.", at=15, seen=(10, 99))]
        first, second = timing.placed(scene(cuts=[(10, 98, 2)], lines=lines), lambda text: 0.5)["lines"]
        self.assertEqual(first["first"], 14, "picture 13 is dropped by the pace")
        self.assertEqual(second["start"], first["end"])


class Script(unittest.TestCase):
    def test_every_scene_cuts_pictures_its_take_has(self):
        known = lengths()
        for part in script.SCENES:
            with self.subTest(scene=part["id"]):
                shown = timing.pictures(part["cuts"])
                self.assertEqual(shown, sorted(shown))
                self.assertGreaterEqual(shown[0], 0)
                self.assertLess(shown[-1], known[part["take"]])

    def test_every_line_fits_the_pictures_it_speaks_of(self):
        parts = timing.film(script.SCENES, spoken_for)
        seconds = sum(part["frames"] for part in parts) / timing.FPS
        self.assertTrue(180 < seconds < 240, seconds)

    def test_the_command_films_the_takes_the_script_uses_and_no_loose_shot(self):
        named = subprocess.run([sys.executable, "-B", str(VERSION / "script.py")], check=True, capture_output=True,
                               text=True).stdout.split()
        self.assertEqual(set(named), {part["take"] for part in script.SCENES})
        self.assertEqual(len(named), len(set(named)))
        self.assertLessEqual(set(named), set(lengths()))
        self.assertFalse({"two", "stream", "energy"} & set(named))

    def test_the_title_and_the_description_can_be_pasted(self):
        chapters = [f"{index}:00 {part['chapter']}" for index, part in enumerate(script.SCENES) if "chapter" in part]
        text = script.description(chapters)
        self.assertEqual(script.SCENES[0].get("chapter"), "Ninety seconds")
        self.assertLessEqual(len(script.TITLE), 100)
        self.assertLessEqual(len(text), 5000)
        self.assertFalse(re.search("[<>]", script.TITLE + text))
        self.assertEqual(text.count(script.DISCUSSION), 1, "one marked place for the version's discussion")

    def test_the_chapters_are_ones_youtube_shows(self):
        starts = [part["at"] / timing.FPS for part in timing.film(script.SCENES, spoken_for) if "chapter" in part]
        self.assertEqual(starts[0], 0)
        self.assertGreaterEqual(len(starts), 3)
        self.assertGreaterEqual(min(end - start for start, end in zip(starts, starts[1:])), 10)

    def test_a_life_of_ninety_seconds_ends_in_the_pictures_shown_and_they_stay_a_moment(self):
        shown = {part["id"]: part["pictures"] for part in timing.film(script.SCENES, spoken_for)}
        tree = json.loads((VERSION / "tree.json").read_text(encoding="utf-8"))
        born = {row["id"]: row["born"] for row in tree["creatures"]}
        for scene_id, take, start in (("alone", "founder", 0), ("dawn", "after", born[tree["founder"]])):
            with self.subTest(scene=scene_id):
                end = start + LIFE_SECONDS * release_story.TICKS
                ticks = release_story.Take(take).ticks
                death = next(picture for picture, tick in enumerate(ticks) if tick >= end)
                self.assertIn(death - 1, shown[scene_id], "the last picture of her life")
                self.assertGreaterEqual(sum(death <= picture < death + timing.FPS for picture in shown[scene_id]),
                                        timing.FPS // 2, "half a second without her")

    def test_the_voice_says_the_numbers_of_the_family_tree(self):
        tree = json.loads((VERSION / "tree.json").read_text(encoding="utf-8"))
        words = {part["id"]: " ".join(line["text"] for line in part["lines"]) for part in script.SCENES}
        living = said(sum(row["lives"] for row in tree["creatures"]))
        self.assertIn(f"All {living} come from that one.", words["tree"])
        self.assertIn(f"there are {living}.", words["dawn"])
        for scene_id in ("newborn", "dawn"):
            self.assertIn(f"umber {said(tree['founder'])}", words[scene_id])

    def test_the_film_opens_with_the_question_of_its_title_and_the_description_names_every_lab(self):
        question = script.SCENES[0]["lines"][0]["text"]
        self.assertTrue(script.TITLE.endswith(f"| {question}"), script.TITLE)
        self.assertTrue(script.DESCRIPTION_INTRO.startswith(question))
        spoken = " ".join(line["text"] for part in script.SCENES for line in part["lines"])
        for lab in ("Evo", "Skatepark", "Reversi", "Demo", "Dotio"):
            self.assertIn(lab, spoken)
            self.assertIn(lab, script.DESCRIPTION_INTRO)

    def test_the_description_tells_which_pictures_are_drawn_and_not_filmed(self):
        drawn = {part["take"] for part in script.SCENES} & DRAWN
        if drawn:
            self.assertRegex(script.DESCRIPTION_NOTES, r"\b(draw(n|ing|ings)?|drew)\b", f"{drawn} come from no program")


@unittest.skipUnless(sys.platform == "linux" and shutil.which("bash"), "the video is cut on Linux")
class Cut(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        directory = tempfile.TemporaryDirectory()
        cls.addClassCleanup(directory.cleanup)
        cls.work = Path(directory.name)
        (cls.work / "voice").mkdir()
        (cls.work / "bin").mkdir()
        ffmpeg = cls.work / "bin" / "ffmpeg"
        ffmpeg.write_text(FFMPEG, encoding="utf-8")
        ffmpeg.chmod(0o755)
        absent = {"onnxruntime", "PIL"} | {name for name in ("numpy",) if importlib.util.find_spec(name) is None}
        environment = dict(KINETRA_FILM_WORK=str(cls.work), KINETRA_FILM_OUTPUT=str(cls.work / "out"),
                           PATH=f"{ffmpeg.parent}{os.pathsep}{os.environ['PATH']}")
        cls.enterClassContext(mock.patch.dict(os.environ, environment))
        cls.enterClassContext(mock.patch.object(sys, "path", list(sys.path)))
        cls.enterClassContext(mock.patch.dict(sys.modules, {name: mock.MagicMock() for name in absent}))
        cls.cut = importlib.import_module("cut")
        cls.enterClassContext(mock.patch.multiple(cls.cut.shared, W=WIDTH, H=HEIGHT))
        cls.cut.shared.Image.frombuffer = lambda mode, size, data, *rest: mock.Mock(
            copy=lambda: mock.Mock(tobytes=lambda: data))
        cls.enterClassContext(mock.patch("builtins.print"))

    @staticmethod
    def picture(index: int) -> bytes:
        return b"%06d" % index * (PICTURE // 6)

    def take(self, name: str, pictures: int, **telemetry) -> None:
        (self.work / f"{name}.mp4").write_bytes(b"".join(self.picture(index) for index in range(pictures)))
        (self.work / f"{name}.jsonl").write_text("".join(
            json.dumps({key: values[index] for key, values in telemetry.items()}) + "\n" for index in range(pictures)))

    def rendered(self, *scenes: dict) -> list[bytes]:
        target = self.work / "picture.mp4"
        self.cut.render(timing.film(list(scenes), lambda text: 0.1), target)
        data = target.read_bytes()
        return [data[at:at + PICTURE] for at in range(0, len(data), PICTURE)]

    def test_the_picture_holds_the_pictures_of_the_cut_and_then_the_black(self):
        self.take("long", 40)
        line = dict(text="A fire.", pause=0, seen=(0, 99))
        black = bytes(PICTURE)
        written = self.rendered(scene(take="long", cuts=[(3, 5), (6, 10, 2), (11, 12, 0.5)], lines=[line], black=0.1),
                                scene(take="long", cuts=[(36, 39)], lines=[line]))
        shown = [None if picture == black else int(picture[:6]) for picture in written]
        self.assertEqual(shown, [3, 4, 5, 6, 8, 10, 11, 11, 12, None, None, None, 36, 37, 38, 39])

    def test_a_take_that_ends_before_its_cut_stops_the_video_instead_of_freezing(self):
        self.take("short", 20)
        part = scene(take="short", cuts=[(10, 29)], tail=1, lines=[dict(text="A fire.", pause=0, seen=(10, 29))])
        with self.assertRaisesRegex(timing.TimingError, "short is shorter than its cut"):
            self.rendered(part)

    def test_a_line_is_refused_when_the_game_was_not_as_it_says(self):
        self.take("told", 100, fires=[4] * 50 + [3] * 50)

        def held(at: int) -> None:
            line = dict(text="Four fires.", at=at, seen=(0, 99), holds=dict(fires=4))
            self.cut.check(timing.film([scene(take="told", cuts=[(0, 99)], lines=[line])], lambda text: 0.1))

        held(46)
        for at in (47, 50):
            with self.subTest(at=at), self.assertRaisesRegex(timing.TimingError, "needs fires 4, .* of told has 3"):
                held(at)

    def test_a_line_is_refused_when_the_game_changed_while_it_was_spoken(self):
        self.take("wavering", 100, fires=[4] * 48 + [3] + [4] * 51)
        line = dict(text="Four fires.", at=47, seen=(0, 99), holds=dict(fires=4))
        with self.assertRaisesRegex(timing.TimingError, "needs fires 4, and picture 48 of wavering has 3"):
            self.cut.check(timing.film([scene(take="wavering", cuts=[(0, 99)], lines=[line])], lambda text: 0.1))

    def test_a_take_whose_counts_are_missing_or_too_short_is_named(self):
        line = dict(text="Four fires.", at=47, seen=(0, 99), holds=dict(fires=4))
        parts = timing.film([scene(take="untold", cuts=[(0, 99)], lines=[line])], lambda text: 0.1)
        with self.assertRaisesRegex(timing.TimingError, "untold.jsonl does not tell fires at picture 47"):
            self.cut.check(parts)
        self.take("untold", 48, fires=[4] * 48)
        with self.assertRaisesRegex(timing.TimingError, "untold.jsonl does not tell fires at picture 48"):
            self.cut.check(parts)

    def test_a_reader_that_is_dropped_before_its_last_picture_ends_its_ffmpeg(self):
        self.take("endless", 0)
        pictures = self.cut.Take("endless").frames(0, 1000)
        next(pictures)
        reader = int((self.work / "endless.mp4.pid").read_text())
        os.kill(reader, 0)
        pictures.close()
        with self.assertRaises(ProcessLookupError):
            os.kill(reader, 0)

    @unittest.skipUnless(importlib.util.find_spec("numpy"), "the sound is mixed with numpy")
    def test_the_files_beside_the_video_tell_when_each_line_is_heard(self):
        self.take("long", 100)
        texts = ("A fire.", "Gone.")
        for text in texts:
            with wave.open(str(self.cut.speak.line_path(text)), "wb") as sound:
                sound.setnchannels(1)
                sound.setsampwidth(2)
                sound.setframerate(self.cut.VOICE_RATE)
                sound.writeframes(b"\x00\x20" * (self.cut.VOICE_RATE // 2))
        parts = timing.film([scene(take="long", cuts=[(0, 59)], tail=0.5, chapter=chapter,
                                   lines=[dict(text=text, pause=0.5, seen=(0, 59))])
                             for text, chapter in zip(texts, ("One", "Two"))], lambda text: 0.5)
        picture = self.work / "picture.mp4"
        picture.touch()
        self.cut.package(parts, picture)
        out = self.work / "out"
        self.assertEqual({path.name for path in out.iterdir()},
                         {"kinetra-lab-video.mp4", "kinetra-lab-video.srt", "kinetra-lab-video-title.txt",
                          "kinetra-lab-video-description.txt", "kinetra-lab-video-transcript.json"})
        self.assertEqual((out / "kinetra-lab-video.srt").read_text().split("\n\n"),
                         ["1\n00:00:00,500 --> 00:00:01,000\nA fire.", "2\n00:00:02,000 --> 00:00:02,500\nGone.\n"])
        self.assertIn("\n0:00 One\n0:01 Two\n", (out / "kinetra-lab-video-description.txt").read_text())
        self.assertEqual((out / "kinetra-lab-video-title.txt").read_text(), script.TITLE + "\n")
        with wave.open(str(self.work / "voice.wav")) as sound:
            heard = sound.readframes(sound.getnframes())
        rate = self.cut.VOICE_RATE * 2
        self.assertEqual([at / 4 for at in range(12) if any(heard[at * rate // 4:(at + 1) * rate // 4])],
                         [0.5, 0.75, 2.0, 2.25])


if __name__ == "__main__":
    unittest.main()
