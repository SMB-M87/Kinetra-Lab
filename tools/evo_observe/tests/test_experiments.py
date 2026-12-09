"""Tests of tools/evo_observe/experiments.py, against a stand-in for kinetra_evo.

Run: python3 -B -m unittest discover -s tools/evo_observe/tests -v   (CTest: kinetra_evo_observe_seeds)
"""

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

# One grazer tribe whose living at the end is 10 + seed + the value of --extra (0 without it),
# and which knows fire with --fire. Every call is logged, so a test can count the runs.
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
        # Seeds 1 to 3: 15, 16, 17 against 11, 12, 13; the control takes the experiment's seeds and seconds.
        self.assertEqual((grazers["n"], grazers["mean"], grazers["control_mean"], grazers["difference"]),
                         (3, 16.0, 12.0, 4.0))
        self.assertEqual(grazers["control"], "base")
        self.assertAlmostEqual(grazers["hedges_g"], 3.2, places=6)
        # The same deaths on both sides: no difference.
        self.assertEqual(rows[("more", "starved")]["difference"], 0.0)
        self.assertEqual(rows[("base", "grazers")]["mean"], 19.0)
        calls = (self.root / "calls.txt").read_text().splitlines()
        # The control runs on seeds 1 to 3 for 60 s, the base file on seed 9 for 999 s: 7 runs.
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
        # `--extra 1` and `--fire` tie at no effect and keep the file's order. `--extra 1` is the base
        # itself, so it runs once: four setups of two seeds.
        self.assertEqual(len((self.root / "calls.txt").read_text().splitlines()), 2 * 4)
        self.assertIn("## sweep: ranking by `grazers`", text)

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


if __name__ == "__main__":
    unittest.main()
