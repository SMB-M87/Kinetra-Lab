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
ONE_MOVING_PICTURE = (("your-turn", "wrong-guess"), ("floor", "closed"))
SILENCE_BEFORE = {"not-on-the-list": 0.6, "took-yours": 0.6, "not-at-you": 0.6, "where-you-will-be": 0.6,
                  "sorry": 0.6, "so-i-did": 0.6, "oops": 0.6, "yours": 0.6, "what-i-cut": 0.6}
OOPS_AFTER_THE_FIRE = (0.8, 1.5)
MOMENTS_OF_THE_HAND = {"moves_out": timeline.HOME_SEEN, "opens": timeline.HAND_OPENS, "takes_it": timeline.HAND_TAKES,
                       "puts_it_down": timeline.HAND_PUTS_DOWN, "opens_again": timeline.HAND_OPENS_AGAIN,
                       "floods": timeline.FLOOD_CHOSEN, "turns_to_it": timeline.HAND_TURNS_TO_IT, "pointer_comes": timeline.HAND_COMES,
                       "opens_kindly": timeline.HAND_OPENS_KINDLY, "feeds": timeline.FOOD_GIVEN,
                       "first_bite": timeline.FIRST_BITE, "young_one": timeline.YOUNG_ONE_COMES,
                       "pictures": timeline.TAKES["hand"].pictures}
MOMENTS_OF_THE_TAKES = {
    "Chase": {"pictures": timeline.TAKES["chase"].pictures, "shot_in": timeline.AIM_SHOWN,
              "arrives_in": timeline.SHOT_LANDS},
    "ClosedMachine": {"pictures": timeline.TAKES["closed-machine"].pictures, "plans_shown_in": timeline.PLANS_SHOWN,
                      "closes_in": timeline.MACHINE_CLOSES},
    "Birth": {"born_in": timeline.CHILD_IS_BORN},
    "Hall": {"done_in": timeline.PRODUCT_IS_DONE},
    "LeftAlone": {"pictures": timeline.TAKES["left-alone"].pictures},
}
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
                   ("closed", timeline.DETOUR_SHOWN), ("hand", timeline.HOME_SEEN),
                   ("hand", timeline.HAND_OPENS), ("hand", timeline.HAND_TAKES), ("hand", timeline.HAND_PUTS_DOWN),
                   ("hand", timeline.HAND_OPENS_AGAIN), ("hand", timeline.FLOOD_CHOSEN), ("hand", timeline.WATER_FULL),
                   ("hand", timeline.HAND_OPENS_KINDLY), ("hand", timeline.FOOD_GIVEN),
                   ("hand", timeline.FIRST_BITE), ("hand", timeline.YOUNG_ONE_COMES),
                   *(("chase", picture) for picture in timeline.SHOTS_FIRED), ("chase", timeline.SHOT_LANDS),
                   ("closed", timeline.PLANS_SHOWN), ("alone-evo", timeline.CHILD_IS_BORN),
                   ("alone-i4sim", timeline.PRODUCT_IS_DONE)]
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
        inside_one_picture = {name for names in ONE_MOVING_PICTURE for name in names[1:]}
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

    def test_the_hand_does_on_the_timeline_what_it_does_in_its_take(self) -> None:
        header = (CAPTURE / "include/capture/scenes/film_takes.h").read_text(encoding="utf-8")
        take = header[header.index("class Hand {"):]
        for name, picture in MOMENTS_OF_THE_HAND.items():
            with self.subTest(moment=name):
                found = re.search(rf"\b{name} = (\d+)", take)
                self.assertTrue(found and int(found[1]) == picture)

    def test_the_film_and_its_takes_agree_on_every_moment(self) -> None:
        header = (CAPTURE / "include/capture/scenes/film_takes.h").read_text(encoding="utf-8")
        for name, moments in MOMENTS_OF_THE_TAKES.items():
            take = re.search(rf"(?:class|struct) {name} \{{.*?\n\}};", header, re.S)
            for moment, picture in moments.items():
                with self.subTest(take=name, moment=moment):
                    found = re.search(rf"\b{moment} = (\d+)", take[0])
                    self.assertTrue(found and int(found[1]) == picture)

    def test_the_aim_comes_soon_and_the_shot_lands_as_the_line_ends(self) -> None:
        line = next(line for line in timeline.LINES if line.key == "where-you-will-be")
        self.assertLessEqual(timeline.AIM_SHOWN / timeline.RATE, 1.5)
        begin, end = timeline.spoken(line)
        self.assertTrue(begin < timeline.when("chase", timeline.SHOT_LANDS) <= end + 0.3)

    def test_the_plans_are_shown_from_the_line_that_closes_the_machine(self) -> None:
        line = next(line for line in timeline.LINES if line.key == "closed-a-machine")
        self.assertLess(abs(timeline.when("closed", timeline.PLANS_SHOWN) - timeline.spoken(line)[0]), 0.1)

    def test_the_lines_about_the_creature_are_checked_in_the_pictures_they_are_spoken_over(self) -> None:
        checked = (CAPTURE / "tests/film_motion_tests.cpp").read_text(encoding="utf-8")
        for key, name in (("hungry", "says_hungry"), ("others-call", "says_others_call"), ("its-home", "says_home"),
                          ("in-the-game", "says_relax")):
            line = next(line for line in timeline.LINES if line.key == key)
            with self.subTest(line=key):
                first, last = map(int, re.search(rf"{name}\{{(\d+), (\d+)\}}", checked).groups())
                self.assertLessEqual(abs(first - line.after * timeline.RATE), 1)
                self.assertLessEqual(abs(last - (line.after + line.seconds) * timeline.RATE), 1)
        spoken = {line.key: timeline.spoken(line)[0] for line in timeline.LINES}
        self.assertGreaterEqual(spoken["anything"], timeline.when("hand", timeline.HAND_OPENS))
        self.assertGreater(spoken["so-i-did"], timeline.when("hand", timeline.HAND_PUTS_DOWN))

    def test_the_hand_speaks_as_it_floods_and_is_sorry_a_second_later(self) -> None:
        spoken = {line.key: timeline.spoken(line)[0] for line in timeline.LINES}
        dies = timeline.when("hand", timeline.FLOOD_CHOSEN)
        self.assertAlmostEqual(spoken["so-i-did"], dies)
        first, last = OOPS_AFTER_THE_FIRE
        self.assertTrue(first <= spoken["oops"] - dies <= last)

    def test_the_flood_is_held_in_the_picture_until_the_hand_has_said_oops(self) -> None:
        line = next(line for line in timeline.LINES if line.key == "oops")
        self.assertGreaterEqual(timeline.when("hand", timeline.HAND_TURNS_TO_IT), timeline.spoken(line)[1])

    def test_every_shot_that_is_seen_is_heard(self) -> None:
        checked = (CAPTURE / "tests/film_takes_tests.cpp").read_text(encoding="utf-8")
        fired = map(int, re.search(r"fired == std::vector\{([\d, ]+)\}", checked)[1].split(","))
        self.assertEqual(sorted(set(fired)), list(timeline.SHOTS_FIRED))

    def test_the_hand_is_yours_as_it_gives_the_food_and_the_picture_is_held(self) -> None:
        line = next(line for line in timeline.LINES if line.key == "yours")
        begin, end = timeline.spoken(line)
        self.assertAlmostEqual(begin, timeline.when("hand", timeline.FOOD_GIVEN))
        self.assertTrue(begin < timeline.when("hand", timeline.FIRST_BITE) <= end)
        self.assertGreaterEqual(timeline.ends("hand") - end, 1)

    def test_the_patches_apply(self) -> None:
        for patch in ("skater.patch", "clean.patch"):
            with self.subTest(patch=patch):
                subprocess.run(["git", "apply", "--check", str(HIDDEN / patch)], cwd=CAPTURE.parents[1], check=True,
                               capture_output=True)

    def test_take_five_is_checked_as_the_fifth_try_that_lands_first(self) -> None:
        patch = (HIDDEN / "skater.patch").read_text(encoding="utf-8")
        self.assertIn('"film-take-five-clip", clean_take<21, 5,', patch.replace("\n+", " ").replace("  ", ""))

    def test_the_wall_and_the_six_worlds_come_early(self) -> None:
        self.assertTrue(10 <= timeline.at("grid") <= 12)
        self.assertEqual({timeline.SHOTS[f"world-{name}"].frames for name in timeline.WORLDS}, {22})

    def test_the_grid_is_full_when_its_number_is_said(self) -> None:
        full = timeline.at("grid", timeline.GRID_FULL / timeline.RATE)
        line = next(line for line in timeline.LINES if line.key == "thirty-three")
        self.assertLessEqual(full, timeline.spoken(line)[1])


if __name__ == "__main__":
    unittest.main()
