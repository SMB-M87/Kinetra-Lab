from __future__ import annotations

import re
import subprocess
import sys
import unittest
from pathlib import Path

sys.dont_write_bytecode = True

CAPTURE = Path(__file__).resolve().parents[1]
RELEASES = CAPTURE / "releases"
HIDDEN = RELEASES / "v0_3_0/hidden"
sys.path.insert(0, str(HIDDEN.parent))

from hidden import captions, rhythm, timeline  # noqa: E402

NUMBER_WORDS = {"twenty-nine": timeline.ROBOTS, "thirty-three": len(timeline.FALLS)}
DRAWN_WITHOUT_A_TAKE = {"grid", "end-card", "black"}
LONGEST_REST = 6
ONE_MOVING_PICTURE = (("your-turn", "wrong-guess"), ("chase", "aim"), ("floor", "closed"))
SILENCE_BEFORE = {"not-on-the-list": 0.6, "took-yours": 0.6, "not-at-you": 0.6, "where-you-will-be": 0.6,
                  "sorry": 0.6, "i-wont": 0.6, "what-i-cut": 0.6}
CREDIT_READ_FOR = 1.5
LONGEST_STOP = 2.5


def scene_names(source: str) -> set[str]:
    names = set(re.findall(r'"([a-z0-9-]+-clip)"', source))
    falls = re.findall(r"Fall\{(\d+), -?1\}", source)
    for kind in re.findall(r'"(film-[a-z]+-)" \+', source):
        names |= {f"{kind}{number}-clip" for number in falls}
    return names


def filmed_scenes() -> set[str]:
    sources = [*(CAPTURE / "src").rglob("*.cpp"), HIDDEN / "skater.patch"]
    return scene_names("\n".join(source.read_text(encoding="utf-8") for source in sources).replace("\n+", "\n"))


class HiddenFilm(unittest.TestCase):
    def test_every_line_is_spoken_inside_its_shots(self) -> None:
        for line in timeline.LINES:
            begin, end = timeline.spoken(line)
            with self.subTest(line=line.key):
                self.assertGreaterEqual(begin, timeline.at(line.shot))
                self.assertLessEqual(end, timeline.ends(line.until or line.shot))

    def test_no_line_talks_through_another(self) -> None:
        spoken = [timeline.spoken(line) for line in timeline.LINES]
        for line, before, after in zip(timeline.LINES[1:], spoken, spoken[1:]):
            with self.subTest(line=line.key):
                self.assertGreater(after[0], before[1])

    def test_a_punch_line_waits_for_its_silence(self) -> None:
        ends = 0.0
        waited = {}
        for line in timeline.LINES:
            begin, end = timeline.spoken(line)
            waited[line.key], ends = begin - ends, end
        for key, least in SILENCE_BEFORE.items():
            with self.subTest(line=key):
                self.assertGreaterEqual(waited[key], least)

    def test_the_voice_never_rests_long(self) -> None:
        spoken = [timeline.spoken(line) for line in timeline.LINES]
        for line, before, after in zip(timeline.LINES[1:], spoken, spoken[1:]):
            with self.subTest(line=line.key):
                self.assertLessEqual(after[0] - before[1], LONGEST_REST)

    def test_nothing_jumps_inside_a_scene_that_is_one_moving_picture(self) -> None:
        for names in ONE_MOVING_PICTURE:
            shots = [timeline.SHOTS[name] for name in names]
            for before, after in zip(shots, shots[1:]):
                with self.subTest(shot=after.name):
                    self.assertEqual(after.takes, before.takes)
                    self.assertEqual(after.begin, before.begin + before.frames)

    def test_every_shot_asks_only_pictures_its_take_has(self) -> None:
        for shot in timeline.SHOTS.values():
            with self.subTest(shot=shot.name):
                self.assertTrue(shot.takes or shot.name in DRAWN_WITHOUT_A_TAKE)
                self.assertGreaterEqual(shot.begin, 0)
                for take in shot.takes:
                    self.assertLess(shot.last_picture(), timeline.TAKES[take].pictures)
                if shot.still and shot.still < shot.frames - 1:
                    self.assertEqual(shot.last_picture() + 1, timeline.TAKES[shot.takes[0]].pictures)

    def test_every_moment_on_the_timeline_is_in_its_shot(self) -> None:
        moments = [("your-turn", timeline.WHITE_DISC_LANDS), ("your-turn", timeline.GUESS_SHOWN),
                   ("wrong-guess", timeline.PLAYER_DISC_LANDS), ("wrong-guess", timeline.WHITE_TAKES_IT),
                   ("closed", timeline.MACHINE_CLOSES),
                   ("closed", timeline.DETOUR_SHOWN), ("night", timeline.HAND_OPENS),
                   ("night", timeline.HAND_CHANGES), ("night", timeline.HAND_LETS_GO),
                   *((shot, picture) for shot, pictures in timeline.SHOTS_FIRED.items() for picture in pictures)]
        for name, picture in moments:
            with self.subTest(shot=name, picture=picture):
                self.assertGreaterEqual(picture, timeline.SHOTS[name].begin)
                self.assertLessEqual(picture, timeline.SHOTS[name].last_picture())

    def test_every_scene_the_film_films_exists_in_the_capture_tool(self) -> None:
        self.assertEqual({take.scene for take in timeline.TAKES.values()} - filmed_scenes(), set())

    def test_the_numbers_that_are_said_are_the_numbers_that_are_shown(self) -> None:
        said = " ".join(line.text.lower() for line in timeline.LINES)
        self.assertEqual({word: number for word, number in NUMBER_WORDS.items() if word in said},
                         {"twenty-nine": 29, "thirty-three": 33})
        patch = (HIDDEN / "skater.patch").read_text(encoding="utf-8")
        self.assertEqual(tuple(int(number) for number in re.findall(r"Fall\{(\d+), -?1\}", patch)), timeline.FALLS)
        self.assertIn(f"falls_in_the_minute = {len(timeline.FALLS)};", patch)
        floor = (CAPTURE / "tests/film_takes_tests.cpp").read_text(encoding="utf-8")
        self.assertIn(f"CHECK(movers.size() == {timeline.ROBOTS});", floor)

    def test_every_cut_of_an_act_falls_on_its_beat(self) -> None:
        inside_one_picture = {name for names in ONE_MOVING_PICTURE for name in names[1:]} - {"aim"}
        for act in timeline.ACTS:
            first = timeline.START[act.shots()[0].name]
            for shot in act.shots():
                if shot.name in inside_one_picture:
                    continue
                with self.subTest(act=act.name, shot=shot.name):
                    self.assertEqual((timeline.START[shot.name] - first) % act.beat, 0)
            self.assertEqual(sum(shot.frames for shot in act.shots()) % act.beat, 0)

    def test_each_act_has_one_piece_of_music_whose_pulse_stops_at_most_once(self) -> None:
        self.assertEqual(tuple(piece.act for piece in rhythm.PIECES), timeline.ACTS)
        for piece in rhythm.PIECES:
            (begin, end), long = timeline.span(piece.act), piece.act.beat / timeline.RATE
            played = rhythm.beats(piece)
            waits = [after.at - before.at for before, after in zip(played, played[1:])]
            with self.subTest(act=piece.act.name):
                self.assertAlmostEqual(played[0].at, begin)
                self.assertLessEqual(sum(wait > 1.01 * long for wait in waits), 1)
                self.assertLessEqual(max(waits) - long, LONGEST_STOP)
                self.assertTrue(all("pulse" in beat.part.layers for beat in played))
                self.assertGreaterEqual(played[-1].at + 1.01 * long, min(end, piece.stop[0]))
                if piece.stop[1] < end:
                    self.assertAlmostEqual(played[-1].at + long, end)

    def test_the_credit_can_be_read(self) -> None:
        shown = timeline.SHOTS["end-card"].frames - timeline.CREDIT_SHOWN
        self.assertGreaterEqual(shown / timeline.RATE, CREDIT_READ_FOR)

    def test_the_captions_say_every_line_in_order(self) -> None:
        text = captions.captions()
        self.assertEqual([part.split("\n")[2] for part in text.strip().split("\n\n")],
                         [line.text for line in timeline.LINES])
        shown = captions.shown()
        for before, after in zip(shown, shown[1:]):
            self.assertLess(before[1], after[0])
        self.assertLessEqual(shown[-1][1], timeline.SECONDS)
        self.assertEqual(captions.clock(75.5), "00:01:15,500")

    def test_the_film_is_no_longer_than_agreed(self) -> None:
        self.assertLessEqual(timeline.SECONDS, 155)

    def test_the_patches_apply(self) -> None:
        for patch in ("skater.patch", "clean.patch"):
            with self.subTest(patch=patch):
                subprocess.run(["git", "apply", "--check", str(HIDDEN / patch)], cwd=CAPTURE.parents[1], check=True,
                               capture_output=True)

    def test_the_wall_and_the_six_worlds_come_early(self) -> None:
        self.assertTrue(10 <= timeline.at("grid") <= 12)
        self.assertEqual({timeline.SHOTS[f"world-{name}"].frames for name in timeline.WORLDS}, {22})

    def test_the_grid_is_full_when_its_number_is_said(self) -> None:
        full = timeline.at("grid", timeline.GRID_FULL / timeline.RATE)
        line = next(line for line in timeline.LINES if line.key == "thirty-three")
        self.assertLessEqual(full, timeline.spoken(line)[1])


if __name__ == "__main__":
    unittest.main()
