from __future__ import annotations

import json
import math
import os
import re
import shlex
import shutil
import socket
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.dont_write_bytecode = True

import test_release_shots as release_shots  # noqa: E402

VERSION = release_shots.RELEASES / "v0_3_0"
SHOOT = VERSION / "shoot.sh"
CAMERA = VERSION / "camera.patch"
EVO = os.environ.get("KINETRA_EVO")
TICKS, PICTURES = 60, 30
CAMERA_VALUES = {"free": 1, "lab": 1, "play": 1, "close": 1, "rules": 1, "take": 2, "go": 3, "flood": 3, "click": 3,
                 "move": 4}


def words_of(script: Path) -> list[list[str]]:
    values, lines = {}, []
    for line in script.read_text(encoding="utf-8").splitlines():
        if named := re.fullmatch(r'(\w+)="([^"$]*)"', line):
            values[named[1]] = named[2]
        elif re.match(r"(camera|take|world|code) ", line):
            known = re.sub(r"(?<=\s)\$(\w+)", lambda name: values.get(name[1], name[0]), line)
            lines.append(shlex.split(known))
    return lines


def script() -> dict[str, dict[str, list[str]]]:
    out: dict[str, dict[str, list[str]]] = {"camera": {}, "take": {}, "world": {}, "code": {}}
    for kind, name, *rest in words_of(SHOOT):
        out[kind][name] = rest
    return out


def steps(text: str) -> dict[str, list[list[float]]]:
    return {key: [[float(value) for value in step.split(":")] for step in value.split(",")]
            for key, value in release_shots.spec_of(text).items()}


class Take:
    def __init__(self, name: str):
        spec, *self.options = script()["take"][name]
        self.spec = release_shots.spec_of(spec)
        self.camera = steps(script()["camera"].get(name, [""])[0])
        self.frames = int(self.spec["frames"])
        keys = [tuple(float(value) for value in key.split(":")) for key in self.spec["speed"].split(",")]
        self.ticks, rate, owed = [0], 0, 0.0
        for frame in range(1, self.frames + 1):
            asked = max(1, math.floor(TICKS * self.speed(keys, frame) + 0.5))
            owed = (owed if asked == rate else 0.0) + asked / PICTURES
            rate, whole = asked, math.floor(owed + 1e-9)
            owed = max(0.0, owed - whole)
            self.ticks.append(self.ticks[-1] + whole)

    @staticmethod
    def speed(keys: list[tuple[float, float]], frame: int) -> float:
        if frame <= keys[0][0]:
            return keys[0][1]
        for (start, low), (end, high) in zip(keys, keys[1:]):
            if frame <= end:
                part = (frame - start) / max(1.0, end - start)
                return math.exp(math.log(low) + (math.log(high) - math.log(low)) * part * part * (3 - 2 * part))
        return keys[-1][1]

    def at(self) -> tuple[float, float]:
        return tuple(float(value) for value in self.spec["at"].split(","))

    def world(self) -> list[str]:
        cut = self.options.index("--seconds")
        return self.options[:cut]


def commanded(options: list[str], commands: list[str]) -> list[dict]:
    with subprocess.Popen([EVO, *options, "--control-port", "0"], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                          stderr=subprocess.PIPE, text=True) as game:
        try:
            port = next(int(line.split(": ")[1]) for line in game.stderr if line.startswith("Control port: "))
            with socket.create_connection(("127.0.0.1", port), timeout=1200) as line, line.makefile("rw") as talk:
                answers = []
                for command in [*commands, "quit"]:
                    talk.write(command + "\n")
                    talk.flush()
                    answers.append(json.loads(talk.readline()))
            game.wait(timeout=60)
        finally:
            game.kill()
    return answers[:-1]


class Story:
    def __init__(self, world: list[str], seconds: int, commands: list[str] | None = None):
        with tempfile.TemporaryDirectory() as directory:
            told = Path(directory) / "told"
            if commands is None:
                subprocess.run([EVO, *world, "--seconds", str(seconds), "--observe", str(told)], check=True,
                               capture_output=True, timeout=1200)
            else:
                self.answers = commanded([*world, "--observe", str(told)], commands)
            for name in ("events", "lineage", "tribes", "camps", "trips"):
                lines = (told / f"{name}.jsonl").read_text(encoding="utf-8").splitlines()
                setattr(self, name, [json.loads(line) for line in lines])
        self.born = {row["id"]: row for row in self.lineage if row["event"] in ("present", "born")}
        self.died = {row["id"]: row for row in self.lineage if row["event"] == "died"}

    def told(self, kind: str, craft: str | None = None) -> list[int]:
        return [row["tick"] for row in self.events if row["kind"] == kind and craft in (None, row.get("craft"))]

    def living(self, tick: int) -> set[int]:
        return {name for name, row in self.born.items() if row["role"] == "grazer" and row["tick"] <= tick
                and not (name in self.died and self.died[name]["tick"] <= tick)}

    def comes_from(self, name: int, founder: int) -> bool:
        while name != founder and self.born[name]["parent"] != name:
            name = self.born[name]["parent"]
        return name == founder

    def minute(self, rows: str, tick: int) -> list[dict]:
        return [row for row in getattr(self, rows) if abs(row["tick"] - tick) <= 1]


class CameraKeys(unittest.TestCase):
    def test_the_camera_asks_the_patch_for_keys_it_reads_in_pictures_the_take_has(self):
        read = set(re.findall(r'move_at\("(\w+)", frame\)', CAMERA.read_text(encoding="utf-8")))
        self.assertEqual(read, set(CAMERA_VALUES))
        lines = script()
        self.assertTrue(lines["camera"])
        self.assertLessEqual(set(lines["camera"]), set(lines["take"]), "a camera without a take")
        for name, (text,) in lines["camera"].items():
            frames = int(release_shots.spec_of(lines["take"][name][0])["frames"])
            for key, moves in steps(text).items():
                with self.subTest(shot=name, key=key):
                    self.assertIn(key, read)
                    for move in moves:
                        self.assertEqual(len(move), CAMERA_VALUES[key])
                        self.assertTrue(1 <= move[0] <= frames, "a picture the take has, after the game took hold")

    def test_every_run_with_its_shared_options_written_out_is_one_kinetra_evo_knows(self):
        known = release_shots.evo_options()
        for kind, runs in script().items():
            for name, words in runs.items():
                if kind == "camera":
                    continue
                with self.subTest(kind=kind, name=name):
                    self.assertFalse([word for word in words if re.fullmatch(r"\$\w+", word)], "a name without a value")
                    self.assertLessEqual({word for word in words if word.startswith("--")}, known)

    @unittest.skipUnless(shutil.which("git"), "git applies the patches")
    def test_the_camera_patch_goes_onto_the_director_and_comes_off_again(self):
        with tempfile.TemporaryDirectory() as directory:
            text = release_shots.DIRECTOR.read_text(encoding="utf-8")
            for name in re.findall(r"^--- a/(\S+)", text, re.M):
                (Path(directory) / name).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy(release_shots.ROOT / name, Path(directory) / name)
            for patch in ([str(release_shots.DIRECTOR)], [str(CAMERA)], ["-R", str(CAMERA)]):
                done = subprocess.run(["git", "apply", *patch], cwd=directory, capture_output=True, text=True,
                                      env=dict(os.environ, GIT_CEILING_DIRECTORIES=str(Path(directory).parent)))
                self.assertEqual((done.returncode, done.stderr), (0, ""), patch)

    def test_the_camera_patch_calls_only_what_the_application_has(self):
        application = (release_shots.ROOT / "labs/evo/include/evo/application.h").read_text(encoding="utf-8")
        called = set(re.findall(r"^\+.*?\bapp_\.(\w+)", CAMERA.read_text(encoding="utf-8"), re.M))
        self.assertGreaterEqual(len(called), 5)
        for name in called:
            self.assertRegex(application, rf"\b{name}\b(\(|\{{)", f"Application::{name}")

    def test_the_drawing_of_fifty_families_shows_the_counts_the_voice_says(self):
        families = json.loads((VERSION / "fifty.json").read_text(encoding="utf-8"))
        for start, huts in {"meadow": 47, "rift": 3}.items():
            rows = families[start]
            self.assertEqual([row["seed"] for row in rows], list(range(1, 51)))
            self.assertTrue(all(row["fire"] for row in rows), "all fifty found fire")
            self.assertEqual(sum(row["hut"] is not None for row in rows), huts)

    def test_a_new_speed_starts_the_clock_without_the_part_of_a_tick_it_still_owed(self):
        def ticks(speed: str) -> list[int]:
            with mock.patch(f"{__name__}.script", return_value={"take": {"a": [f"speed={speed} frames=4"]}, "camera": {}}):
                return Take("a").ticks

        self.assertEqual(ticks("0:0.75"), [0, 1, 3, 4, 6])
        self.assertEqual(ticks("0:0.75,1:0.75,2:1.25,4:1.25"), [0, 1, 3, 6, 8])
        self.assertEqual(ticks("0:0.75,1:0.75,2:1.75,3:1.25,4:1.25"), [0, 1, 4, 6, 9])


@unittest.skipUnless(EVO, "KINETRA_EVO names no program to live the film's hour with")
class FilmStory(unittest.TestCase):
    def test_the_founder_has_four_children_and_dies_under_a_camera_that_stays(self):
        take = Take("founder")
        story = Story(take.world(), 95)
        children = [row["tick"] for row in story.lineage if row["event"] == "born" and row["parent"] == 1]
        self.assertEqual(len(children), 4)
        self.assertTrue(take.ticks[240] < children[0] < take.ticks[330], "the child the voice waits for")
        end = story.died[1]["tick"]
        self.assertAlmostEqual(end / TICKS, 90, delta=0.5)
        let_go = take.ticks[int(take.camera["free"][0][0])]
        self.assertTrue(let_go - 1 <= end <= let_go + 30, "the camera lets go just before")
        self.assertGreater(take.ticks[-1], end + 60)
        self.assertGreater(min(story.told("fire_lit"), default=10**9), end, "she never saw a fire")
        last = Take("last")
        self.assertEqual(len(Story(last.world(), math.ceil(last.ticks[-1] / TICKS)).born), 1, "alone to the end")

    def test_the_first_night_has_its_fire_and_its_six(self):
        take = Take("night")
        story = Story(take.world(), math.ceil(take.ticks[-1] / TICKS))
        dark, fire = story.told("night_dark")[0], story.told("fire_lit")[0]
        self.assertTrue(take.ticks[500] < dark < take.ticks[700], "nightfall after the voice has told of it")
        self.assertTrue(dark + 180 < fire < take.ticks[900], "some seconds in the dark, then the fire")
        camp = min(story.minute("camps", 14400),
                   key=lambda row: math.dist((row["x"], row["y"]), take.at()))
        self.assertLess(math.dist((camp["x"], camp["y"]), take.at()), 1, "the camp the camera looks at")
        caught = [row["tick"] for row in story.died.values() if row["cause"] == "caught"]
        self.assertEqual(len(caught), 6)
        there, back = (take.ticks[int(step[0])] for step in take.camera["go"])
        self.assertGreaterEqual(sum(there + 60 < tick < back - 10 for tick in caught), 5, "while the camera is there")

    def test_the_first_stone_comes_over_the_ford_and_starts_a_camp(self):
        take = Take("walk")
        ((picture, walker),) = take.camera["take"]
        story = Story(take.world(), 360)
        born = story.born[walker]["tick"]
        self.assertTrue(take.ticks[10] < born <= take.ticks[int(picture)] - 1)
        self.assertAlmostEqual((take.ticks[300] - born) / TICKS, 10, delta=1.5)
        (trip,) = [row for row in story.trips if row["id"] == walker]
        self.assertFalse(trip["knew"], "it does not know there is a way")
        self.assertTrue(take.ticks[800] < trip["end_tick"] < take.ticks[1000], "at the stone")
        crossed = story.told("crossed")[0]
        self.assertTrue(trip["end_tick"] < crossed < take.ticks[-1] - 60, "home with it")
        self.assertIn(crossed, story.told("camp_founded"))
        _, *ford = Take("hand").camera["go"][0]
        camps = [(row["x"], row["y"]) for row in story.minute("camps", 21600)]
        self.assertLess(min(math.dist(camp, ford) for camp in camps), 1, "the new camp by the ford")

    def test_the_hand_moves_a_grazer_and_its_flood_puts_out_a_fire(self):
        take = Take("hand")
        ((lifted, mover, *there),), ((drowned, *water),) = take.camera["move"], take.camera["flood"]
        self.assertEqual(take.camera["take"], [[30, mover]], "the camera shows the grazer that is moved")
        self.assertEqual(take.camera["go"][0][1:], water, "the camera goes where the water comes")
        zoom = float(take.spec["zoom"].split(":")[1])
        aside, up = (abs(put - seen) * zoom for put, seen in zip(there, take.at()))
        self.assertTrue(aside < 900 and up < 500, "it is put down inside the picture of 1920 by 1080")
        lift, flood = take.ticks[int(lifted) - 1], take.ticks[int(drowned) - 1]
        story = Story(take.world(), 0, [f"run-to {lift}", f"hand move {mover:g} {there[0]:g} {there[1]:g}",
                                        f"run-to {flood}", f"hand flood {water[0]:g} {water[1]:g}",
                                        f"run-to {take.ticks[-1]}"])
        self.assertEqual([answer for answer in story.answers if not answer["ok"]], [], "the game refuses the hand")
        self.assertIn(mover, story.living(take.ticks[30]))
        self.assertIn(mover, story.living(take.ticks[-1]), "it lives on where it was put")
        out = [tick for tick in story.told("fire_out") if tick > lift]
        self.assertTrue(out and flood <= out[0] <= flood + 2, "the water puts out a fire at once")

    def test_the_village_gets_its_house_field_cart_and_mine_in_one_take(self):
        take = Take("village")
        story = Story(take.world(), 1140)
        start, end = take.ticks[12], take.ticks[500]
        firsts = [story.told("built", craft) or story.told("craft_found", craft)
                  for craft in ("building", "farming", "wheel", "smelting", "engine", "mining")]
        self.assertTrue(all(firsts), "all six crafts")
        order = [first[0] for first in firsts]
        self.assertEqual(order, sorted(order))
        self.assertTrue(start < order[0] and order[-1] < end, order)
        self.assertGreater(order[-1], take.ticks[430], "the mine closes the fast part")
        camp = min(story.minute("camps", 68400), key=lambda row: math.dist((row["x"], row["y"]), take.at()))
        self.assertLess(math.dist((camp["x"], camp["y"]), take.at()), 1)
        self.assertTrue(camp["huts"] and camp["field"] and camp["mine"], "the camp the camera looks at has the mine")

    def test_the_sixth_night_leaves_eight_of_forty_four_with_grazer_942_among_them(self):
        down, night = Take("backout"), Take("sixth")
        story = Story(night.world(), 1802)
        parent, child = (int(step[1]) for step in down.camera["take"])
        self.assertEqual(int(night.camera["take"][0][1]), child)
        self.assertEqual(story.born[child]["parent"], parent)
        born = story.born[child]["tick"]
        self.assertTrue(born - 1 <= down.ticks[int(down.camera["take"][1][0])] <= born + 30, "just born")
        self.assertIn("mining", story.born[child]["know_how"])
        self.assertIn(parent, story.living(down.ticks[int(down.camera["take"][0][0])]))
        self.assertEqual(story.minute("tribes", 28 * 3600)[0]["camps"], 23)
        dusk, dawn = 29 * 3600, 30 * 3600
        self.assertLess(down.ticks[-150], dusk, "the light goes at the end of the shot before")
        self.assertGreater(down.ticks[-1], dusk)
        self.assertEqual(len(story.living(dusk)), 44)
        fires = {row["tick"]: row["fires"] for row in story.tribes if row["role"] == "grazer"}
        self.assertEqual([count for tick, count in fires.items() if abs(tick - dusk) <= 1 or abs(tick - dawn) <= 1],
                         [4, 0])
        out = max(tick for tick in story.told("fire_out") if tick < dawn)
        self.assertLess(max(tick for tick in story.told("fire_lit") if tick < dawn), out)
        self.assertTrue(night.ticks[1015] < out < night.ticks[1100], "the last fire, after the fast part")
        for tick in (out + 10, dawn):
            self.assertEqual(len(story.living(tick)), 8)
        self.assertIn(child, story.living(dawn))
        self.assertEqual(len(story.living(night.ticks[-1])), 8, "nobody is born under the last word")

    def test_everybody_nine_minutes_later_comes_from_grazer_942(self):
        take = Take("after")
        founder = int(take.camera["take"][0][1])
        story = Story(take.world(), 2341)
        dawn, count = 30 * 3600, 39 * 3600
        end = story.died[founder]["tick"]
        children = [row["tick"] for row in story.lineage if row["event"] == "born" and row["parent"] == founder]
        self.assertGreaterEqual(sum(dawn <= tick < end for tick in children), 4)
        self.assertTrue(take.ticks[880] < end < take.ticks[975] - 10, "the shot stays a moment after she has gone")
        living = story.living(count)
        self.assertEqual(len(living), 57)
        self.assertEqual({name for name in living if not story.comes_from(name, founder)}, set())
        self.assertTrue(all("mining" in story.born[name]["know_how"] for name in living))
        for tick in range(take.ticks[1500], take.ticks[1740] + 1):
            self.assertEqual(story.living(tick), living, "the 57 of that minute, in every picture of the held clock")

    def test_the_drawn_family_tree_is_the_lineage_the_game_gives(self):
        drawn = json.loads((VERSION / "tree.json").read_text(encoding="utf-8"))
        take = Take("after")
        self.assertEqual(drawn["founder"], int(take.camera["take"][0][1]))
        self.assertTrue(take.ticks[1486] <= drawn["tick"] <= take.ticks[1760], "the minute of the held clock")
        story = Story(take.world(), drawn["tick"] // TICKS + 1)
        living, line = story.living(drawn["tick"]), {drawn["founder"]}
        for name in living:
            while name not in line:
                line.add(name)
                name = story.born[name]["parent"]
        self.assertEqual(drawn["creatures"], [
            {"id": name, "parent": story.born[name]["parent"], "born": story.born[name]["tick"], "lives": name in living}
            for name in sorted(line)])

    def test_the_drawing_of_fifty_families_has_the_ticks_the_game_gives(self):
        families = json.loads((VERSION / "fifty.json").read_text(encoding="utf-8"))
        world = Take("night").world()
        self.assertEqual(world[-2:], ["--seed", "50"])
        for start, seed, seconds in (("meadow", 50, 460), ("rift", 2, 140)):
            with self.subTest(start=start, seed=seed):
                story = Story([*world[:-1], str(seed), "--start", start], seconds)
                row = families[start][seed - 1]
                self.assertEqual(row["fire"], story.told("fire_lit")[0])
                if row["hut"] <= seconds * TICKS:
                    self.assertEqual(row["hut"], story.told("built", "building")[0])

    def test_the_line_that_is_sent_dies_out_in_the_picture(self):
        take = Take("send")
        seconds, name, *world = script()["code"]["send"]
        with tempfile.TemporaryDirectory() as directory:
            code = subprocess.run([EVO, *world, "--seconds", seconds, "--code"], check=True, capture_output=True,
                                  text=True, timeout=1200).stdout.splitlines()[-1]
            file = Path(directory) / "send.evo"
            file.write_text(f"{name} {code}\n", encoding="utf-8")
            told = subprocess.run([EVO, "--open-world", "--send", str(file), "--seconds", "1800"], check=True,
                                  capture_output=True, text=True, timeout=1200).stdout
        ended = re.search(rf"{name}'s line died out after (\d+) min (\d+) s", told)
        self.assertIsNotNone(ended, told[-300:])
        ticks = (int(ended[1]) * 60 + int(ended[2])) * TICKS
        self.assertTrue(take.ticks[300] < ticks < take.ticks[-120], "in the fast part, with time to read the panel")


if __name__ == "__main__":
    unittest.main()
