from __future__ import annotations

import json
import math
import os
import re
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
RELEASES = ROOT / "tools" / "capture" / "releases"
DIRECTOR = RELEASES / "v0_2_0" / "director.patch"
SHORTS = ROOT / "tools" / "capture" / "shorts" / "shorts.patch"
EVO_MAIN = ROOT / "labs" / "evo" / "src" / "main.cpp"
EVO_WORLD = ROOT / "labs" / "evo" / "include" / "evo" / "world.h"
COMPILER = shutil.which(os.environ.get("CXX") or "c++")


def director_words() -> tuple[set[str], set[str]]:
    text = DIRECTOR.read_text(encoding="utf-8")
    keys = set(re.findall(r'spec_(?:\.count\(|\.at\(|\[)"(\w+)"', text))
    keys |= set(re.findall(r'\bat\("(\w+)", frame\)', text))
    modes = set(re.findall(r'(?:follow_|role) == "(\w+)"', text))
    return keys, modes


def evo_options() -> set[str]:
    text = EVO_MAIN.read_text(encoding="utf-8")
    usage = text[text.index("constexpr const char *usage"):]
    usage = usage[: usage.index(";")]
    return set(re.findall(r"--[a-z][a-z-]*", usage))


def shots(script: Path) -> tuple[list[tuple[str, str, list[str]]], dict[str, tuple[str, list[str]]]]:
    takes, worlds = [], {}
    for line in script.read_text(encoding="utf-8").splitlines():
        if not re.match(r"(take|world) ", line):
            continue
        words = shlex.split(line, comments=True)
        if len(words) >= 3 and words[0] == "take":
            takes.append((words[1], words[2], words[3:]))
        elif len(words) >= 3 and words[0] == "world":
            worlds[words[1]] = (words[2], words[3:])
    return takes, worlds


def meadow_half_extents() -> tuple[float, float]:
    found = re.search(r"Vec2 half_extents\{(\d+), (\d+)\}", EVO_WORLD.read_text(encoding="utf-8"))
    return float(found[1]), float(found[2])


def short_shots(version: str) -> dict[str, dict[str, list]]:
    code = """
import json, sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
import shorts_version
numbers = sorted(path.stem[5:] for path in shorts_version.FOLDER.glob("short[0-9][0-9].py"))
made = {number: shorts_version.script(number) for number in numbers}
print(json.dumps({number: {key: getattr(script, key, []) for key in ("SHOTS", "WORLDS")}
                  for number, script in made.items()}))
"""
    done = subprocess.run([sys.executable, "-B", "-c", code, str(SHORTS.parent)], capture_output=True, text=True,
                          check=True, env=dict(os.environ, KINETRA_SHORTS_VERSION=version))
    return json.loads(done.stdout)


def spec_of(spec: str) -> dict[str, str]:
    return dict(item.split("=", 1) if "=" in item else (item, "1") for item in spec.split())


def filmed_seconds(spec: dict[str, str]) -> float:
    keys = [tuple(float(value) for value in key.split(":")) for key in spec["speed"].split(",")]
    keys.append((float(spec["frames"]), keys[-1][1]))
    return sum((end - start) * (low + high) / 2 / 30 for (start, low), (end, high) in zip(keys, keys[1:]))


def floats(text: str) -> float:
    return struct.unpack(">f", bytes.fromhex(text))[0]


def stored(path: Path) -> tuple[list[tuple[float, float, float]], list[tuple[float, float, float, float]]]:
    rocks, creatures = [], []
    for line in path.read_text(encoding="utf-8").splitlines():
        words = line.split()
        if len(words) == 4 and words[0] == "r":
            rocks.append(tuple(floats(word) for word in words[1:]))
        elif words and words[0] == "c":
            creatures.append(tuple(floats(word) for word in words[15:19]))
    return rocks, creatures


class ReleaseShots(unittest.TestCase):
    def setUp(self):
        self.keys, self.modes = director_words()
        self.options = evo_options()
        self.scripts = sorted(RELEASES.glob("*/shoot.sh"))

    def test_the_parser_finds_the_director_and_every_version(self):
        self.assertIn("follow", self.keys)
        self.assertIn("speed", self.keys)
        self.assertIn("point", self.modes)
        self.assertIn("--movement", self.options)
        self.assertGreaterEqual(len(self.scripts), 2)

    @unittest.skipUnless(shutil.which("git"), "git applies the patches")
    def test_the_director_and_the_shorts_patch_apply_to_the_tree(self):
        with tempfile.TemporaryDirectory() as directory:
            for name in re.findall(r"^--- a/(\S+)", DIRECTOR.read_text(encoding="utf-8"), re.M):
                (Path(directory) / name).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy(ROOT / name, Path(directory) / name)
            for patch in (DIRECTOR, SHORTS):
                with self.subTest(patch=patch.name):
                    done = subprocess.run(["git", "apply", str(patch)], cwd=directory, capture_output=True, text=True,
                                          env=dict(os.environ, GIT_CEILING_DIRECTORIES=str(Path(directory).parent)))
                    self.assertEqual((done.returncode, done.stderr), (0, ""), "repair it before a video needs it")

    @unittest.skipUnless(shutil.which("git") and COMPILER, "git applies the patches and a compiler reads the result")
    def test_evo_compiles_with_both_film_patches(self):
        includes = ["external/Kinetra/include", "launcher/include"]
        includes += [f"labs/{lab}/include" for lab in ("shared", "demo", "dotio", "i4sim", "reversi")]
        with tempfile.TemporaryDirectory() as directory:
            evo = Path(directory) / "labs" / "evo"
            for part in ("include", "src"):
                shutil.copytree(ROOT / "labs" / "evo" / part, evo / part)
            for patch in (DIRECTOR, SHORTS):
                subprocess.run(["git", "apply", str(patch)], cwd=directory, check=True, capture_output=True,
                               env=dict(os.environ, GIT_CEILING_DIRECTORIES=str(Path(directory).parent)))
            for source in ("main.cpp", "presentation/recording.cpp"):
                with self.subTest(source=source):
                    done = subprocess.run([COMPILER, "-std=gnu++20", "-fsyntax-only", "-DEVO_RUNTIME",
                                           f"-I{evo / 'include'}", *(f"-I{ROOT / path}" for path in includes),
                                           str(evo / "src" / source)], capture_output=True, text=True)
                    self.assertEqual(done.returncode, 0, done.stderr[:3000])

    def test_every_short_asks_the_patched_evo_for_what_it_reads(self):
        keys = self.keys | set(re.findall(r'spec_\.count\("(\w+)"', SHORTS.read_text(encoding="utf-8")))
        shorts = short_shots("v0.2.0")
        self.assertTrue(any(made["SHOTS"] for made in shorts.values()))
        for number, made in shorts.items():
            for name, _, spec, options in made["SHOTS"]:
                with self.subTest(short=number, shot=name):
                    words = spec_of(spec)
                    self.assertLessEqual(set(words) - keys, set(), "keys the patched director does not read")
                    follow = words.get("follow", "none")
                    self.assertTrue(follow in self.modes or follow.startswith("camp"), follow)
                    self.assertGreater(int(words["frames"]), 0)
                    named = {option for option in options if option.startswith("--")}
                    self.assertLessEqual(named - self.options, set(), "options kinetra_evo does not know")
            for name, _, options in made["WORLDS"]:
                with self.subTest(short=number, world=name):
                    named = {option for option in options if option.startswith("--")}
                    self.assertLessEqual(named - self.options, set(), "options kinetra_evo does not know")

    def test_every_take_asks_the_director_for_what_it_reads(self):
        for script in self.scripts:
            takes, _ = shots(script)
            self.assertTrue(takes, script)
            for name, spec, _ in takes:
                with self.subTest(script=script.parent.name, shot=name):
                    words = spec_of(spec)
                    self.assertLessEqual(set(words) - self.keys, set(), "keys the director does not read")
                    follow = words.get("follow", "none")
                    self.assertTrue(follow in self.modes or follow.startswith("camp"), follow)
                    if follow == "point":
                        self.assertIn("at", words, "a point to follow")
                    self.assertGreater(int(words["frames"]), 0)
                    for keyed in ("zoom", "speed"):
                        for key in words.get(keyed, "").split(",") if keyed in words else []:
                            frame, value = key.split(":")
                            self.assertGreaterEqual(int(frame), 0)
                            self.assertGreater(float(value), 0)

    def test_every_take_and_world_passes_options_kinetra_evo_knows(self):
        for script in self.scripts:
            takes, worlds = shots(script)
            runs = [(name, options) for name, _, options in takes]
            runs += [(name, options) for name, (_, options) in worlds.items()]
            for name, options in runs:
                with self.subTest(script=script.parent.name, run=name):
                    named = {option for option in options if option.startswith("--")}
                    self.assertLessEqual(named - self.options, set(), "options kinetra_evo does not know")
            for name, _, options in takes:
                if "--load-world" in options:
                    world = options[options.index("--load-world") + 1]
                    self.assertIn(Path(world.replace('"', "")).stem, worlds, f"{name} loads a world never stored")

    def test_the_stream_is_slow_motion_around_a_rock_in_a_world_of_bodies(self):
        takes, worlds = shots(RELEASES / "v0_3_0" / "shoot.sh")
        stream = {name: (spec_of(spec), options) for name, spec, options in takes}["stream"]
        spec, options = stream
        self.assertEqual(spec["follow"], "point")
        self.assertTrue(all(0 < float(key.split(":")[1]) < 1 for key in spec["speed"].split(",")))
        world = Path(options[options.index("--load-world") + 1]).stem
        _, made = worlds[world]
        self.assertEqual(made[made.index("--movement") + 1], "body")

    def test_the_stream_shows_no_strip_outside_its_world(self):
        takes, worlds = shots(RELEASES / "v0_3_0" / "shoot.sh")
        spec, options = {name: (spec_of(spec), options) for name, spec, options in takes}["stream"]
        _, made = worlds[Path(options[options.index("--load-world") + 1]).stem]
        self.assertNotIn("--habitat", made, "the meadow, whose size this test reads")
        widest = min(float(key.split(":")[1]) for key in spec["zoom"].split(","))
        point = (float(value) for value in spec["at"].split(","))
        for axis, at, pixels, half in zip(("sides", "top and bottom"), point, FILM_PIXELS, meadow_half_extents()):
            with self.subTest(axis=axis):
                self.assertLessEqual(abs(at) + pixels / 2 / widest, half, "the picture ends inside the world")

    @unittest.skipUnless(os.environ.get("KINETRA_EVO"), "KINETRA_EVO names no program to run the stream with")
    def test_the_stream_starts_with_a_group_passing_its_rock(self):
        takes, worlds = shots(RELEASES / "v0_3_0" / "shoot.sh")
        spec, options = {name: (spec_of(spec), options) for name, spec, options in takes}["stream"]
        seconds, made = worlds[Path(options[options.index("--load-world") + 1]).stem]
        point = tuple(float(value) for value in spec["at"].split(","))
        moments = []
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "stream.world"
            run = [*made, "--seconds", seconds]
            for _ in range(math.ceil(filmed_seconds(spec)) + 1):
                subprocess.run([os.environ["KINETRA_EVO"], *run, "--save-world", str(path)],
                               check=True, capture_output=True, timeout=600)
                moments.append(stored(path))
                run = ["--load-world", str(path), "--seconds", "1"]
        rocks, _ = moments[0]
        rock = min(rocks, key=lambda r: math.dist(r[:2], point))
        self.assertLess(math.dist(rock[:2], point), 0.5, "a rock where the camera looks")
        groups = [[c for c in creatures if math.dist(c[:2], rock[:2]) < rock[2] + STREAM_REACH
                   and math.hypot(c[2], c[3]) > STREAM_SPEED] for _, creatures in moments]
        for second, near in enumerate(groups):
            with self.subTest(second=second):
                self.assertGreaterEqual(len(near), STREAM_GROUP, "a group moving past it")
        east, north = (sum(c[axis] for c in groups[0]) for axis in (2, 3))
        sides = {east * (c[1] - rock[1]) > north * (c[0] - rock[0]) for c in groups[0]}
        self.assertEqual(sides, {False, True}, "it passes left and right of the rock")


    def test_the_energy_shot_shows_the_flows_panel_of_a_world_of_flow(self):
        takes, worlds = shots(RELEASES / "v0_3_0" / "shoot.sh")
        spec, options = {name: (spec_of(spec), options) for name, spec, options in takes}["energy"]
        self.assertEqual(spec["stats"], "1", "the panel shows with the statistics")
        self.assertEqual(spec.get("debug"), "1", "the panel shows in debug mode only")
        director = DIRECTOR.read_text(encoding="utf-8")
        for key, member in {"stats": "statistics", "debug": "debug"}.items():
            self.assertIn(f'app_.{member} = spec_.count("{key}")', director, "the director sets it")
        self.assertRegex(director, FILM_WINDOW, "the window the layout test of the flows panel looks at")
        seconds, made = worlds[Path(options[options.index("--load-world") + 1]).stem]
        self.assertEqual(made[made.index("--ecology") + 1], "flow")
        self.assertEqual(float(seconds) % 60, 0)
        self.assertGreater(filmed_seconds(spec), 61)

    @unittest.skipUnless(os.environ.get("KINETRA_EVO"), "KINETRA_EVO names no program to grow the energy world")
    def test_the_energy_shot_turns_over_a_minute_with_light_and_catches(self):
        takes, worlds = shots(RELEASES / "v0_3_0" / "shoot.sh")
        spec, options = {name: (spec_of(spec), options) for name, spec, options in takes}["energy"]
        seconds, made = worlds[Path(options[options.index("--load-world") + 1]).stem]
        minute = 60 * (math.floor(float(seconds) / 60) + 1)
        with tempfile.TemporaryDirectory() as directory:
            observed = Path(directory) / "observed"
            subprocess.run([os.environ["KINETRA_EVO"], *made, "--seconds", str(minute), "--observe", str(observed)],
                           check=True, capture_output=True, timeout=600)
            lines = [json.loads(line) for line in (observed / "ledger.jsonl").read_text().splitlines()]
        line = min(lines, key=lambda row: abs(row["seconds"] - minute))
        self.assertLess(abs(line["seconds"] - minute), 1)
        self.assertGreater(line["flows"]["light"], 0, "the plants took light in that minute")
        self.assertGreater(line["flows"]["eaten"], 0, "the grazers ate")
        self.assertGreater(line["flows"]["caught"], 0, "the hunters caught")
        self.assertGreater(line["stocks"]["hunters"], 0, "hunters live")


FILM_WINDOW = r'getenv\("EVO_FILM"\) \? 1920 : 1280, std::getenv\("EVO_FILM"\) \? 1080 : 800'
FILM_PIXELS = 1920, 1080
STREAM_GROUP, STREAM_SPEED, STREAM_REACH = 5, 1.0, 3.0


if __name__ == "__main__":
    unittest.main()
