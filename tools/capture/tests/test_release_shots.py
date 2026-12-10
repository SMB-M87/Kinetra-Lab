"""Checks of the shots that a version's video films (tools/capture/releases/*/shoot.sh).

Run: python3 -B -m unittest discover -s tools/capture/tests -v   (CTest: kinetra_capture_tour_tools)
A shot is one `take` line: a name, the director's spec, and the options of kinetra_evo; a
stored world it starts from is one `world` line. No test renders a shot; these hold every
shot to what the director (v0_2_0/director.patch) reads and what kinetra_evo accepts, so a
renamed option or mode stops here and not in a render. With KINETRA_EVO set to the program,
the slow-motion stream of v0.3.0 is also run headless to its first frame, which has to show
a group passing its rock, and the energy shot's world is grown to the minute that turns over in
it, which has to have taken light and caught grazers. Those worlds grow from the founders'
schools and test a choice of scene, not code, so CTest runs them only on request
(kinetra_capture_release_stream and kinetra_capture_release_energy, label release-shot): the
release shoot runs them first (releases/v0_3_0/footage.sh), and so does a scene picked again.
"""

from __future__ import annotations

import json
import math
import os
import re
import shlex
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
EVO_MAIN = ROOT / "labs" / "evo" / "src" / "main.cpp"


def director_words() -> tuple[set[str], set[str]]:
    """The spec keys and the follow modes the director reads; a mode starting with `camp` is a camp."""
    text = DIRECTOR.read_text(encoding="utf-8")
    keys = set(re.findall(r'spec_(?:\.count\(|\.at\(|\[)"(\w+)"', text))
    keys |= set(re.findall(r'\bat\("(\w+)", frame\)', text))
    modes = set(re.findall(r'follow_ == "(\w+)"', text))
    return keys, modes


def evo_options() -> set[str]:
    """Every option kinetra_evo's usage names."""
    text = EVO_MAIN.read_text(encoding="utf-8")
    usage = text[text.index("constexpr const char *usage"):]
    usage = usage[: usage.index(";")]
    return set(re.findall(r"--[a-z][a-z-]*", usage))


def shots(script: Path) -> tuple[list[tuple[str, str, list[str]]], dict[str, tuple[str, list[str]]]]:
    """The takes (name, spec, options) and the stored worlds (name: seconds, options) of a script."""
    takes, worlds = [], {}
    for line in script.read_text(encoding="utf-8").splitlines():
        # Only the calls; the helpers above them are bash of other shapes.
        if not re.match(r"(take|world) ", line):
            continue
        words = shlex.split(line, comments=True)
        if len(words) >= 3 and words[0] == "take":
            takes.append((words[1], words[2], words[3:]))
        elif len(words) >= 3 and words[0] == "world":
            worlds[words[1]] = (words[2], words[3:])
    return takes, worlds


def spec_of(spec: str) -> dict[str, str]:
    return dict(item.split("=", 1) if "=" in item else (item, "1") for item in spec.split())


def floats(text: str) -> float:
    return struct.unpack(">f", bytes.fromhex(text))[0]


def stored(path: Path) -> tuple[list[tuple[float, float, float]], list[tuple[float, float, float, float]]]:
    """The rocks (x, y, radius) and creatures (x, y, velocity x, velocity y) of a stored world."""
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
        # Slower than real time from its first frame to its last.
        self.assertTrue(all(0 < float(key.split(":")[1]) < 1 for key in spec["speed"].split(",")))
        world = Path(options[options.index("--load-world") + 1]).stem
        _, made = worlds[world]
        self.assertEqual(made[made.index("--movement") + 1], "body")

    @unittest.skipUnless(os.environ.get("KINETRA_EVO"), "KINETRA_EVO names no program to run the stream with")
    def test_the_stream_starts_with_a_group_passing_its_rock(self):
        takes, worlds = shots(RELEASES / "v0_3_0" / "shoot.sh")
        spec, options = {name: (spec_of(spec), options) for name, spec, options in takes}["stream"]
        seconds, made = worlds[Path(options[options.index("--load-world") + 1]).stem]
        point = tuple(float(value) for value in spec["at"].split(","))
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "stream.world"
            subprocess.run([os.environ["KINETRA_EVO"], *made, "--seconds", seconds, "--save-world", str(path)],
                           check=True, capture_output=True, timeout=600)
            rocks, creatures = stored(path)
        rock = min(rocks, key=lambda r: math.dist(r[:2], point))
        self.assertLess(math.dist(rock[:2], point), 0.5, "a rock where the camera looks")
        near = [c for c in creatures if math.dist(c[:2], rock[:2]) < rock[2] + STREAM_REACH
                and math.hypot(c[2], c[3]) > STREAM_SPEED]
        self.assertGreaterEqual(len(near), STREAM_GROUP, "a group moving past it")


    def test_the_energy_shot_shows_the_flows_panel_of_a_world_of_flow(self):
        takes, worlds = shots(RELEASES / "v0_3_0" / "shoot.sh")
        spec, options = {name: (spec_of(spec), options) for name, spec, options in takes}["energy"]
        self.assertEqual(spec["stats"], "1", "the panel shows with the statistics")
        seconds, made = worlds[Path(options[options.index("--load-world") + 1]).stem]
        self.assertEqual(made[made.index("--ecology") + 1], "flow")
        # The panel counts whole minutes: the world starts on one, and the shot runs past its end.
        self.assertEqual(float(seconds) % 60, 0)
        keys = [tuple(float(value) for value in key.split(":")) for key in spec["speed"].split(",")]
        keys.append((float(spec["frames"]), keys[-1][1]))
        simulated = sum((end - start) * (low + high) / 2 / 30
                        for (start, low), (end, high) in zip(keys, keys[1:]))
        self.assertGreater(simulated, 61)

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


# What the stream's first frame has to show: this many creatures moving faster than this within
# this far of the rock's edge (units of the meadow; a body's radius is 0.5).
STREAM_GROUP, STREAM_SPEED, STREAM_REACH = 5, 1.0, 3.0


if __name__ == "__main__":
    unittest.main()
