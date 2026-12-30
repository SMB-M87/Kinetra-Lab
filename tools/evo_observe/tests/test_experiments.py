from __future__ import annotations

import contextlib
import io
import json
import stat
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "evo_observe"))

import experiments  # noqa: E402

STAND_IN = """
import json, sys
from pathlib import Path
args = sys.argv[1:]
seed = int(args[args.index("--seed") + 1])
directory = Path(args[args.index("--observe") + 1])
extra = int(args[args.index("--extra") + 1]) if "--extra" in args else 0
with open(Path(sys.argv[0]).parent / "calls.txt", "a") as log:
    log.write(" ".join(args) + "\\n")
row = {"tick": 3600, "seconds": 60.0, "tribe": 0, "school": "meadow", "role": "grazer",
       "living": 10 + seed + extra, "births": 0, "founded": 0, "starved": seed, "aged": 0, "caught": 0,
       "energy": 1.0, "generation": 1.0, "max_generation": 1, "knowing": {"fire": 1 if "--fire" in args else 0}}
(directory / "tribes.jsonl").write_text(json.dumps(row) + "\\n")
"""


class VaryTests(unittest.TestCase):
    def test_an_option_is_set_added_or_removed(self):
        world = ["--habitat", "open", "--settle", "--drift", "0.1"]
        self.assertEqual(experiments.vary(world, "--drift", "0"), ["--habitat", "open", "--settle", "--drift", "0"])
        self.assertEqual(experiments.vary(world, "--crafts", "2"), [*world, "--crafts", "2"])
        self.assertEqual(experiments.vary(world, "--settle", False), ["--habitat", "open", "--drift", "0.1"])
        self.assertEqual(experiments.vary(world, "--drift", False), ["--habitat", "open", "--settle"])
        self.assertEqual(experiments.vary(world, "--no-bodies", True), [*world, "--no-bodies"])
        self.assertEqual(experiments.vary(world, "--settle", True), ["--habitat", "open", "--drift", "0.1", "--settle"])


class ExperimentTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.root = Path(self.directory.name)
        self.program = self.root / "stand_in"
        self.program.write_text(f"#!{sys.executable}\n{STAND_IN}")
        self.program.chmod(self.program.stat().st_mode | stat.S_IXUSR)

    def tearDown(self):
        self.directory.cleanup()

    def write(self, name: str, data: dict) -> Path:
        path = self.root / name
        path.write_text(json.dumps(data))
        return path

    def run_experiments(self, *files: Path) -> tuple[int, str]:
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            status = experiments.main(["--program", str(self.program), "--output", str(self.root / "out"),
                                       "--jobs", "2", *map(str, files)])
        return status, out.getvalue()

    def findings(self) -> list[dict]:
        return [json.loads(line) for line in (self.root / "out" / "findings.jsonl").read_text().splitlines()]

    def test_an_experiment_against_its_control_file(self):
        control = self.write("base.json", {"world": ["--habitat", "open"], "seeds": "9-9", "seconds": 999})
        more = self.write("more.json", {"name": "more", "world": ["--habitat", "open", "--extra", "4"],
                                        "seeds": "1-3", "seconds": 60, "control": "base.json"})
        status, text = self.run_experiments(more, control)
        self.assertEqual(status, 0, text)
        rows = {(row["experiment"], row["quantity"]): row for row in self.findings()}
        grazers = rows[("more", "grazers")]
        self.assertEqual((grazers["n"], grazers["mean"], grazers["control_mean"], grazers["difference"]),
                         (3, 16.0, 12.0, 4.0))
        self.assertEqual(grazers["control"], "base")
        self.assertAlmostEqual(grazers["hedges_g"], 3.2, places=6)
        self.assertEqual(rows[("more", "starved")]["difference"], 0.0)
        self.assertEqual(rows[("base", "grazers")]["mean"], 19.0)
        calls = (self.root / "calls.txt").read_text().splitlines()
        self.assertEqual(len(calls), 7)
        out = self.root / "out"
        self.assertTrue((out / "runs" / "more" / "seed-2" / "tribes.jsonl").exists())
        self.assertEqual(json.loads((out / "runs" / "base" / "setup.json").read_text())["seeds"], [1, 2, 3])
        self.assertIn("## more", text)
        self.assertIn("Against `base`.", (out / "findings.md").read_text())

    def test_a_sweep_varies_one_setting_at_a_time_and_ranks_them(self):
        sweep = self.write("sweep.json", {"name": "sweep", "world": ["--habitat", "open", "--extra", "1"],
                                          "seeds": "1-2", "seconds": 60,
                                          "sweep": {"measure": "grazers",
                                                    "settings": {"--extra": ["1", "0", "9"], "--fire": [True]}}})
        status, text = self.run_experiments(sweep)
        self.assertEqual(status, 0, text)
        ranking = sorted((row for row in self.findings() if row["quantity"] == "grazers" and "rank" in row),
                         key=lambda row: row["rank"])
        self.assertEqual([row["setting"] for row in ranking], ["--extra 9", "--extra 0", "--extra 1", "--fire"])
        crafts = [row for row in self.findings() if row["quantity"] == "crafts" and row["setting"] == "--fire"][0]
        self.assertEqual((crafts["mean"], crafts["control_mean"]), (1.0, 0.0))
        self.assertEqual(len((self.root / "calls.txt").read_text().splitlines()), 2 * 4)
        self.assertIn("## sweep: ranking by `grazers`", text)

    def test_a_quantity_that_the_control_does_not_have_is_shown_without_a_difference(self):
        self.program.write_text(self.program.read_text() + """
if "--seasons" in args:
    rows = [{"seconds": 60.0, "of": "tribe", "tribe": 0, "season": 1.0 + seed / 4}]
    (directory / "ground.jsonl").write_text("".join(json.dumps(row) + "\\n" for row in rows))
""")
        sweep = self.write("layers.json", {"name": "layers", "world": ["--settle"], "seeds": "1-2", "seconds": 60,
                                           "sweep": {"measure": "season_grazers",
                                                     "settings": {"--seasons": ["on"]}}})
        status, text = self.run_experiments(sweep)
        self.assertEqual(status, 0, text)
        rows = {(row["setting"], row["quantity"]): row for row in self.findings()}
        season = rows[("--seasons on", "season_grazers")]
        self.assertEqual((season["n"], season["mean"]), (2, 137.5))
        self.assertEqual((season["control_n"], season["control_mean"], season["difference"], season["hedges_g"]),
                         (0, None, None, None))
        self.assertEqual((rows[("base", "season_grazers")]["n"], rows[("--seasons on", "soil_grazers")]["n"]), (0, 0))
        self.assertIn("ranking by `season_grazers`", text)

    def test_an_experiment_run_again_without_its_ground_says_nothing_about_the_soil(self):
        self.program.write_text(self.program.read_text() + """
if "--ground" in args:
    rows = [{"seconds": 60.0, "of": "tribe", "tribe": 0, "grazers": 0.5}, {"seconds": 60.0, "of": "world", "barren": 7}]
    (directory / "ground.jsonl").write_text("".join(json.dumps(row) + "\\n" for row in rows))
""")
        counts = []
        for world in (["--settle", "--ground", "on"], ["--settle"]):
            layers = self.write("layers.json", {"name": "layers", "world": world, "seeds": "1-2", "seconds": 60})
            status, text = self.run_experiments(layers)
            self.assertEqual(status, 0, text)
            rows = {row["quantity"]: row["n"] for row in self.findings()}
            counts.append((rows["grazers"], rows["soil_grazers"], rows["barren"]))
        self.assertEqual(counts, [(2, 2, 2), (2, 0, 0)])

    def test_a_large_world_that_names_no_carcasses_runs_without_them(self):
        large = ("--one-founder", "--habitat", "regions")
        self.assertEqual(experiments.stated(large), [*large, "--carcasses", "off"])
        self.assertEqual(experiments.stated((*large, "--carcasses", "on")), [*large, "--carcasses", "on"])
        self.assertEqual(experiments.stated(("--habitat", "open")), ["--habitat", "open"])
        file = self.write("large.json", {"name": "large", "world": list(large), "seeds": "1-1", "seconds": 60,
                                         "sweep": {"settings": {"--carcasses": ["on"]}}})
        status, text = self.run_experiments(file)
        self.assertEqual(status, 0, text)
        calls = (self.root / "calls.txt").read_text()
        self.assertEqual((calls.count("--carcasses off"), calls.count("--carcasses on")), (1, 1), calls)

    def test_the_recorded_setup_is_the_one_that_ran_and_equal_setups_run_once(self):
        large = ["--one-founder", "--habitat", "regions"]
        silent = self.write("silent.json", {"name": "silent", "world": large, "seeds": "1-2", "seconds": 60,
                                            "control": {"name": "said", "world": ["--carcasses", "off", *large]}})
        swept = self.write("swept.json", {"name": "swept", "world": large, "seeds": "1-2", "seconds": 60,
                                          "sweep": {"settings": {"--carcasses": ["on", "off", False]}}})
        status, text = self.run_experiments(silent, swept)
        self.assertEqual(status, 0, text)
        calls = (self.root / "calls.txt").read_text().splitlines()
        self.assertEqual(len(calls), 2 * 2, calls)
        recorded = {path.parent.name: json.loads(path.read_text())
                    for path in (self.root / "out" / "runs").glob("*/setup.json")}
        self.assertEqual(recorded, {
            "silent": {"world": [*large, "--carcasses", "off"], "seeds": [1, 2], "seconds": 60},
            "swept.--carcasses-on": {"world": [*large, "--carcasses", "on"], "seeds": [1, 2], "seconds": 60}})
        for setup in recorded.values():
            self.assertEqual(sum(" ".join(setup["world"]) in call for call in calls), 2, calls)

    def test_an_option_that_needs_a_value_and_has_none_is_refused(self):
        large = ["--one-founder", "--habitat", "regions"]
        cases = [{"world": large, "sweep": {"settings": {"--carcasses": [True]}}},
                 {"world": large, "sweep": {"settings": {"--carcasses": ["on", True]}}},
                 {"world": [*large, "--carcasses"]}, {"world": ["--carcasses", *large]},
                 {"world": large, "control": {"world": [*large, "--carcasses"]}},
                 {"world": ["--settle"], "sweep": {"settings": {"--carcasses": [True]}}}]
        for number, data in enumerate(cases):
            with self.subTest(data=data):
                file = self.write(f"bare{number}.json", {**data, "seeds": "1-1", "seconds": 60})
                status, text = self.run_experiments(file)
                self.assertEqual(status, 2, text)
                self.assertIn(f"bare{number}.json", text)
                self.assertIn("--carcasses needs a value", text)
        self.write("control.json", {"world": ["--settle", "--drift"]})
        status, text = self.run_experiments(self.write("named.json", {"world": ["--settle"], "seeds": "1-1",
                                                                      "seconds": 60, "control": "control.json"}))
        self.assertEqual(status, 2, text)
        self.assertIn("--drift needs a value", text)
        self.assertFalse((self.root / "calls.txt").exists())
        switched = self.write("switched.json", {"world": large, "seeds": "1-1", "seconds": 60,
                                                "sweep": {"settings": {"--no-bodies": [True],
                                                                       "--carcasses": ["on", False]}}})
        status, text = self.run_experiments(switched)
        self.assertEqual(status, 0, text)

    def test_a_failed_seed_is_left_out_and_reported(self):
        failing = self.root / "failing"
        failing.write_text(f"#!{sys.executable}\nimport sys\nsys.exit(0 if '1' == sys.argv[2] else 4)\n")
        failing.chmod(failing.stat().st_mode | stat.S_IXUSR)
        plain = self.write("plain.json", {"seeds": "1-2", "seconds": 60})
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            status = experiments.main(["--program", str(failing), "--output", str(self.root / "out"), str(plain)])
        self.assertEqual(status, 1, out.getvalue())
        self.assertIn("plain seed 2 failed", out.getvalue())
        grazers = [row for row in self.findings() if row["quantity"] == "grazers"][0]
        self.assertEqual((grazers["n"], grazers["mean"]), (1, 0.0))

    def test_invalid_files_are_refused(self):
        cases = [{"seeds": "3-1"}, {"seconds": 0}, {"world": "--settle"}, {"colour": 1},
                 {"control": {"world": []}, "sweep": {"settings": {"--x": ["1"]}}},
                 {"sweep": {"settings": {}}}, {"sweep": {"measure": "joy", "settings": {"--x": ["1"]}}},
                 {"sweep": {"settings": {"x": ["1"]}}}, {"control": 3}, {"control": "missing.json"}]
        for number, data in enumerate(cases):
            status, text = self.run_experiments(self.write(f"bad{number}.json", data))
            self.assertEqual(status, 2, f"{data}: {text}")
        self.assertFalse((self.root / "out").exists())


class LayerFileTests(unittest.TestCase):
    starts = ("open", "meadow", "maze", "rift", "river")

    def setUp(self):
        folder = ROOT / "tools" / "evo_observe" / "examples" / "layers"
        self.experiments = {path.stem: experiments.load(path) for path in folder.glob("*.json")}

    def test_each_start_has_its_layers_apart_and_together_against_the_same_control(self):
        self.assertEqual(sorted(self.experiments),
                         sorted(name for start in self.starts for name in (start, f"{start}-both")))
        for start in self.starts:
            with self.subTest(start=start):
                alone, both = self.experiments[start], self.experiments[f"{start}-both"]
                counted = list(alone.setup.world)
                self.assertEqual(counted[counted.index("--ground") + 1], "watch")
                self.assertNotIn("--seasons", counted)
                self.assertIn(start, counted)
                self.assertEqual(both.control, (start, alone.setup))
                worn = experiments.vary(counted, "--ground", "on")
                self.assertEqual({label: sorted(setup.world) for label, setup in alone.variants},
                                 {"--ground on": sorted(worn), "--seasons on": sorted([*counted, "--seasons", "on"])})
                self.assertEqual(sorted(both.setup.world), sorted([*worn, "--seasons", "on"]))

    def test_every_layer_runs_the_same_eight_seeds_over_two_whole_years(self):
        setups = experiments.directories(list(self.experiments.values()))
        self.assertEqual(len(setups), 4 * len(self.starts))
        for setup, name in setups.items():
            with self.subTest(name=name):
                self.assertEqual((setup.seeds, setup.seconds), (tuple(range(1, 9)), 2 * 1200))


class CarcassFileTests(unittest.TestCase):
    starts = ("open", "meadow", "maze", "rift", "river")

    def setUp(self):
        folder = ROOT / "tools" / "evo_observe" / "examples" / "carcasses"
        self.experiments = {path.stem: experiments.load(path) for path in folder.glob("*.json")}

    def test_each_start_has_carcasses_and_growth_apart_and_together_against_the_same_control(self):
        plain = [name for start in self.starts for name in (start, f"{start}-ground")]
        self.assertEqual(sorted(self.experiments), sorted([*plain, *(f"{name}-both" for name in plain)]))
        for name in plain:
            with self.subTest(name=name):
                alone, both = self.experiments[name], self.experiments[f"{name}-both"]
                self.assertEqual((alone.name, both.name), (name, f"{name}-both"))
                world = list(alone.setup.world)
                self.assertIn(name.removesuffix("-ground"), world)
                self.assertEqual("--ground" in world, name.endswith("-ground"))
                self.assertNotIn("--carcasses", world)
                self.assertNotIn("--growth", world)
                self.assertEqual(both.control, (name, alone.setup))
                carcasses, growth = ["--carcasses", "on"], ["--growth", "on"]
                self.assertEqual({label: sorted(setup.world) for label, setup in alone.variants},
                                 {"--carcasses on": sorted([*world, *carcasses]),
                                  "--growth on": sorted([*world, *growth])})
                self.assertEqual(sorted(both.setup.world), sorted([*world, *carcasses, *growth]))

    def test_the_ground_is_all_that_sets_the_files_with_a_ground_apart(self):
        for start in self.starts:
            with self.subTest(start=start):
                self.assertEqual(sorted(self.experiments[f"{start}-ground"].setup.world),
                                 sorted([*self.experiments[start].setup.world, "--ground", "on"]))

    def test_every_setting_runs_the_same_eight_seeds_as_long(self):
        setups = experiments.directories(list(self.experiments.values()))
        self.assertEqual(len(setups), 4 * 2 * len(self.starts))
        for setup, name in setups.items():
            with self.subTest(name=name):
                self.assertEqual((setup.seeds, setup.seconds), (tuple(range(1, 9)), 2400))


class PartTests(unittest.TestCase):
    setUp, tearDown, write = ExperimentTests.setUp, ExperimentTests.tearDown, ExperimentTests.write

    def play(self, output: str, *options: str) -> tuple[int, str]:
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            status = experiments.main(["--program", str(self.program), "--output", str(self.root / output), *options])
        return status, out.getvalue()

    def batch(self) -> str:
        (self.root / "batch").mkdir()
        self.write("batch/plain.json", {"seeds": "1-3", "seconds": 60})
        self.write("batch/warm.json", {"world": ["--extra", "5"], "seeds": "1-2", "seconds": 60,
                                       "control": "plain.json"})
        return str(self.root / "batch")

    def test_parts_brought_together_find_what_one_machine_finds(self):
        batch = self.batch()
        self.assertEqual(self.play("whole", batch)[0], 0)
        for part in ("1", "2"):
            status, text = self.play(f"parts/{part}", "--part", f"{part}/2", batch)
            self.assertEqual(status, 0, text)
        calls = (self.root / "calls.txt").read_text().splitlines()
        status, text = self.play("together", "--gather", str(self.root / "parts"), batch)
        self.assertEqual(status, 0, text)
        self.assertEqual((self.root / "calls.txt").read_text().splitlines(), calls)
        whole, together = self.root / "whole", self.root / "together"
        self.assertEqual((together / "findings.md").read_text(), (whole / "findings.md").read_text())
        for path in whole.glob("runs/*/s*"):
            other = together / path.relative_to(whole)
            self.assertTrue(other.exists(), other)
            if path.suffix in (".json", ".jsonl"):
                self.assertEqual(other.read_text(), path.read_text())

    def test_a_seed_that_no_part_has_is_reported_missing(self):
        batch = self.batch()
        self.assertEqual(self.play("parts/2", "--part", "2/2", batch)[0], 0)
        status, text = self.play("together", "--gather", str(self.root / "parts"), batch)
        self.assertEqual(status, 1, text)
        self.assertIn("plain seed 1 missing", text)
        self.assertIn("plain seed 3 missing", text)
        self.assertNotIn("seed 2 missing", text)

    def test_parts_of_another_length_or_with_a_seed_twice_are_refused(self):
        batch = self.batch()
        self.assertEqual(self.play("parts/1", "--part", "2/2", batch)[0], 0)
        status, text = self.play("other", "--gather", str(self.root / "parts"), "--seconds", "30", batch)
        self.assertEqual(status, 2, text)
        self.assertIn("another world or length", text)
        self.assertEqual(self.play("parts/2", "--part", "2/3", batch)[0], 0)
        status, text = self.play("twice", "--gather", str(self.root / "parts"), batch)
        self.assertEqual(status, 2, text)
        self.assertIn("seed 2 is in another part too", text)

    def test_one_length_replaces_that_of_every_file(self):
        batch = self.batch()
        self.assertEqual(self.play("short", "--seconds", "7", batch)[0], 0)
        calls = (self.root / "calls.txt").read_text().splitlines()
        self.assertEqual(len(calls), 3 + 2 + 2)
        self.assertTrue(all("--seconds 7 --report 7 " in call for call in calls), calls)

    def test_a_part_or_a_folder_that_cannot_be_is_refused(self):
        batch = self.batch()
        (self.root / "empty").mkdir()
        cases = [["--part", "0/2", batch], ["--part", "3/2", batch], ["--part", "1", batch], ["--seconds", "0", batch],
                 [str(self.root / "empty")], ["--gather", str(self.root / "empty"), batch],
                 ["--gather", str(self.root / "nowhere"), batch]]
        for options in cases:
            with self.subTest(options=options):
                self.assertEqual(self.play("out", *options)[0], 2)
        self.assertFalse((self.root / "calls.txt").exists())

    def test_more_parts_than_seeds_still_play_every_seed_once(self):
        batch = self.batch()
        self.assertEqual(self.play("whole", batch)[0], 0)
        (self.root / "calls.txt").unlink()
        for part in range(1, 6):
            status, text = self.play(f"parts/{part}", "--part", f"{part}/5", batch)
            self.assertEqual(status, 0, text)
        self.assertEqual(len((self.root / "calls.txt").read_text().splitlines()), 3 + 2 + 2)
        status, text = self.play("together", "--gather", str(self.root / "parts"), batch)
        self.assertEqual(status, 0, text)
        self.assertEqual((self.root / "together" / "findings.jsonl").read_text(),
                         (self.root / "whole" / "findings.jsonl").read_text())

    def test_a_seed_that_failed_in_its_part_is_reported_failed_and_the_rest_distilled(self):
        self.program.write_text(self.program.read_text() + """
if seed == 2:
    print("the ground gave way")
    sys.exit(3)
""")
        lone = str(self.write("lone.json", {"name": "lone", "seeds": "1-3", "seconds": 60}))
        self.assertEqual(self.play("parts/1", "--part", "1/2", lone)[0], 0)
        self.assertEqual(self.play("parts/2", "--part", "2/2", lone)[0], 1)
        status, text = self.play("together", "--gather", str(self.root / "parts"), lone)
        self.assertEqual(status, 1, text)
        self.assertIn("lone seed 2 failed", text)
        self.assertNotIn("missing", text)
        directory = self.root / "together" / "runs" / "lone"
        runs = [json.loads(line) for line in (directory / "runs.jsonl").read_text().splitlines()]
        self.assertEqual([(run["seed"], run["status"], run["returncode"]) for run in runs],
                         [(1, "done", 0), (2, "failed", 3), (3, "done", 0)])
        self.assertEqual((directory / "seed-2" / "census.txt").read_text(), "the ground gave way\n")
        rows = [json.loads(line) for line in (self.root / "together" / "findings.jsonl").read_text().splitlines()]
        self.assertEqual([(row["n"], row["mean"]) for row in rows if row["quantity"] == "grazers"], [(2, 12.0)])

    def test_a_seed_stopped_halfway_a_line_costs_only_itself(self):
        self.program.write_text(self.program.read_text() + """
if seed == 3:
    import time
    with open(directory / "tribes.jsonl", "a") as file:
        file.write(json.dumps(row).partition('", "role"')[0])
    time.sleep(30)
""")
        plain = self.write("plain.json", {"world": ["--habitat", "open"], "seeds": "1-5", "seconds": 60})
        status, text = self.play("parts/a", "--part", "1/2", "--limit", "3", str(plain))
        self.assertEqual(status, 1, text)
        self.assertIn("plain seed 3 timeout", text)
        self.assertTrue((self.root / "parts/a/runs/plain/seed-3/tribes.jsonl").read_text().endswith('"meadow'))
        self.assertEqual(self.play("parts/b", "--part", "2/2", str(plain))[0], 0)
        status, text = self.play("out", "--gather", str(self.root / "parts"), str(plain))
        self.assertEqual(status, 1, text)
        self.assertIn("plain seed 3 timeout", text)
        self.assertNotIn("missing", text)
        summary = (self.root / "out" / "runs" / "plain" / "summary.md").read_text()
        self.assertRegex(summary, r"\| 3 \| timeout \| [0-9.]+ \| meadow \| 13 \|")
        for seed in (1, 2, 4, 5):
            self.assertRegex(summary, rf"\| {seed} \| done \| [0-9.]+ \| meadow \| {10 + seed} \|")
        rows = [json.loads(line) for line in (self.root / "out" / "findings.jsonl").read_text().splitlines()]
        self.assertEqual([(row["n"], row["mean"]) for row in rows if row["quantity"] == "grazers"], [(4, 13.0)])

    def test_parts_of_another_world_are_refused(self):
        played = str(self.write("lone.json", {"name": "lone", "world": ["--extra", "5"], "seeds": "1", "seconds": 60}))
        self.assertEqual(self.play("parts/1", played)[0], 0)
        asked = str(self.write("lone.json", {"name": "lone", "world": ["--extra", "6"], "seeds": "1", "seconds": 60}))
        status, text = self.play("together", "--gather", str(self.root / "parts"), asked)
        self.assertEqual(status, 2, text)
        self.assertIn("another world or length", text)

    def test_gathering_again_into_the_same_folder_keeps_nothing_of_the_first_time(self):
        batch = self.batch()
        for part in ("1", "2"):
            self.assertEqual(self.play(f"parts/{part}", "--part", f"{part}/2", batch)[0], 0)
        self.assertEqual(self.play("together", "--gather", str(self.root / "parts"), batch)[0], 0)
        (self.root / "parts" / "1").rename(self.root / "part-1")
        status, text = self.play("together", "--gather", str(self.root / "parts"), batch)
        self.assertEqual(status, 1, text)
        self.assertIn("plain seed 1 missing", text)
        summary = (self.root / "together" / "runs" / "plain" / "summary.jsonl").read_text().splitlines()
        self.assertEqual([json.loads(line)["seed"] for line in summary], [2])

    def test_an_output_that_is_one_of_the_parts_is_refused_and_left_whole(self):
        batch = self.batch()
        for part in ("1", "2"):
            self.assertEqual(self.play(f"parts/{part}", "--part", f"{part}/2", batch)[0], 0)
        before = {path: path.read_bytes() for path in (self.root / "parts").rglob("*") if path.is_file()}
        status, text = self.play("parts/1", "--gather", str(self.root / "parts"), batch)
        self.assertEqual(status, 2, text)
        self.assertIn("cannot be one of the parts", text)
        self.assertEqual({path: path.read_bytes() for path in (self.root / "parts").rglob("*") if path.is_file()},
                         before)

    def test_a_lone_part_without_a_folder_of_its_own_is_gathered(self):
        batch = self.batch()
        self.assertEqual(self.play("parts", batch)[0], 0)
        status, text = self.play("together", "--gather", str(self.root / "parts"), batch)
        self.assertEqual(status, 0, text)
        self.assertEqual((self.root / "together" / "findings.jsonl").read_text(),
                         (self.root / "parts" / "findings.jsonl").read_text())

    def test_the_seeds_of_an_interrupted_part_are_missing_and_the_rest_distilled(self):
        batch = self.batch()
        for lost in ("setup.json", "runs.jsonl"):
            with self.subTest(lost=lost):
                for part in ("1", "2"):
                    self.assertEqual(self.play(f"{lost}/{part}", "--part", f"{part}/2", batch)[0], 0)
                (self.root / lost / "1" / "runs" / "plain" / lost).unlink()
                status, text = self.play(f"together-{lost}", "--gather", str(self.root / lost), batch)
                self.assertEqual(status, 1, text)
                self.assertIn("plain seed 1 missing", text)
                self.assertIn("plain seed 3 missing", text)
                self.assertNotIn("warm seed", text)
                rows = [json.loads(line) for line in
                        (self.root / f"together-{lost}" / "findings.jsonl").read_text().splitlines()]
                self.assertEqual([(row["experiment"], row["n"]) for row in rows if row["quantity"] == "grazers"],
                                 [("plain", 1), ("warm", 2)])

    def test_two_experiments_of_one_name_are_refused(self):
        for folder in ("carcasses", "layers"):
            (self.root / folder).mkdir()
            self.write(f"{folder}/maze.json", {"world": ["--extra", str(len(folder))], "seeds": "1", "seconds": 60})
        status, text = self.play("out", str(self.root / "carcasses"), str(self.root / "layers"))
        self.assertEqual(status, 2, text)
        self.assertIn(str(self.root / "carcasses" / "maze.json"), text)
        self.assertIn(str(self.root / "layers" / "maze.json"), text)
        self.assertFalse((self.root / "calls.txt").exists())

    def test_one_length_reaches_a_sweep_and_makes_equal_worlds_run_once(self):
        short = str(self.write("short.json", {"name": "short", "world": ["--extra", "1"], "seeds": "1-2", "seconds": 60,
                                              "sweep": {"settings": {"--extra": ["2", "3"]}}}))
        long = str(self.write("long.json", {"name": "long", "world": ["--extra", "3"], "seeds": "1-2", "seconds": 90}))
        status, text = self.play("out", "--seconds", "7", short, long)
        self.assertEqual(status, 0, text)
        calls = (self.root / "calls.txt").read_text().splitlines()
        self.assertEqual(len(calls), 3 * 2)
        self.assertTrue(all("--seconds 7 " in call for call in calls), calls)


class BatchFileTests(unittest.TestCase):
    def setUp(self):
        folder = ROOT / "tools" / "evo_observe" / "examples" / "v0_3_0"
        self.experiments = {path.stem: experiments.load(path) for path in folder.glob("*.json")}

    def test_no_world_is_compared_with_itself(self):
        def played(setup: experiments.Setup) -> list[str]:
            world = list(setup.world)
            return sorted(world if "--movement" in world else [*world, "--movement", "body"])

        for name, experiment in self.experiments.items():
            if experiment.control:
                with self.subTest(name=name):
                    self.assertNotEqual(played(experiment.setup), played(experiment.control[1]))

    def test_one_line_starts_at_four_places_with_carcasses_and_without(self):
        for start in ("meadow", "maze", "rift", "river"):
            with self.subTest(start=start):
                line = self.experiments[f"line-{start}"]
                world = ["--graduates", "--settle", "--one-founder", "--habitat", "regions", "--start", start]
                self.assertEqual(line.setup, experiments.Setup((*world, "--carcasses", "on"), tuple(range(1, 51)), 3600))
                self.assertEqual(line.control[1].world, (*world, "--carcasses", "off"))


if __name__ == "__main__":
    unittest.main()
