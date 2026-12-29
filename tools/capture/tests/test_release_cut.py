from __future__ import annotations

import re
import subprocess
import sys
import unittest
from pathlib import Path

sys.dont_write_bytecode = True

import test_release_shots as release_shots  # noqa: E402

VERSION = release_shots.RELEASES / "v0_3_0"
sys.path.insert(0, str(VERSION))

import script  # noqa: E402
import timing  # noqa: E402

LETTERS_PER_SECOND = 17
OWN_LENGTHS = {"fifty": 750, "catch": 720}


def spoken_for(text: str) -> float:
    return len(text) / LETTERS_PER_SECOND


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
        self.assertTrue(300 < seconds < 420, seconds)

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


if __name__ == "__main__":
    unittest.main()
