from __future__ import annotations

import contextlib
import io
import json
import os
import re
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

try:
    import yaml

    HAVE_YAML = True
except ImportError:
    HAVE_YAML = False

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "evo_observe"))

import observe_seeds as runner  # noqa: E402

STAND_IN = """
import json, sys, time
from pathlib import Path
args = sys.argv[1:]
seed = int(args[args.index("--seed") + 1])
directory = Path(args[args.index("--observe") + 1])
print("arguments", " ".join(args))
if seed == 13:
    sys.exit(3)
if seed == 14:
    time.sleep(30)
lines = []
for minute, seconds in enumerate((60.0, 120.0)):
    for tribe, school in ((0, "meadow"), (1, "maze")):
        living = 0 if tribe == 1 and seed % 2 == 1 and minute == 1 else 10 + seed + minute
        lines.append({"tick": 3600 * (minute + 1), "seconds": seconds, "tribe": tribe, "school": school,
                      "role": "grazer", "living": living, "births": 2, "founded": 0, "starved": 1, "aged": 1,
                      "caught": 0, "energy": 2.0, "generation": 3.0, "max_generation": 4 + minute,
                      "knowing": {"fire": minute * tribe, "building": 0}})
    lines.append({"tick": 3600, "seconds": seconds, "tribe": 0, "school": "meadow", "role": "hunter",
                  "living": 5, "births": 0, "founded": 0, "starved": 0, "aged": 0, "caught": 0,
                  "energy": 1.0, "generation": 0.0, "max_generation": 0})
(directory / "tribes.jsonl").write_text("".join(json.dumps(line) + "\\n" for line in lines))
# Under --ecology flow a ledger: light 1000 a minute, grazers 10 + seed, hunters 1; the second minute
# is night.
if "--ecology" in args and args[args.index("--ecology") + 1] == "flow":
    ledger = [{"seconds": 60.0, "flows": {"light": 1000.0, "eaten": 10.0 + seed, "caught": 1.0}},
              {"seconds": 120.0, "flows": {"light": 0.0, "eaten": 0.0, "caught": 0.0}}]
    (directory / "ledger.jsonl").write_text("".join(json.dumps(line) + "\\n" for line in ledger))
if "--acts" in args:
    gifts = [{"to_kin": seed, "energy_to_kin": 1.5, "to_friends": 2, "energy_to_friends": 0.25}] * 2
    (directory / "gifts.jsonl").write_text("".join(json.dumps(line) + "\\n" for line in gifts))
"""


class SeedTests(unittest.TestCase):
    def test_seeds_are_ranges_and_lists(self):
        self.assertEqual(runner.parse_seeds("1-3"), [1, 2, 3])
        self.assertEqual(runner.parse_seeds("5,1-2,2"), [1, 2, 5])
        for text in ("", "3-1", "a", "1,,2", "-2"):
            with self.assertRaises(ValueError, msg=text):
                runner.parse_seeds(text)


class ActsWorkflowTests(unittest.TestCase):
    def test_it_measures_each_act_alone_beside_worlds_without_and_only_reads(self):
        text = (ROOT / ".github" / "workflows" / "evo-acts.yml").read_text(encoding="utf-8")
        self.assertEqual(dict(re.findall(r"(?m)^ {10}([a-z-]+)\|(.*)$", text)),
                         {"none": "", "one-parent": "--bonds --asexual", "two-parents": "--bonds",
                          "near": "--bonds --acts near", "share": "--bonds --acts share",
                          "call": "--bonds --acts call", "all": "--bonds --acts all"})
        self.assertEqual(re.findall(r"(?m)^on:\n  (\w+):", text), ["workflow_dispatch"])
        self.assertEqual(re.findall(r"(?m)^ *permissions:\n((?: +\S.*\n)+)", text), ["  contents: read\n"])
        for block in re.findall(r"run: \|\n((?: {10}.*\n|\n)+)", text):
            self.assertNotIn("${{", block)


    def test_experiment_files_take_the_place_of_the_arms(self):
        text = (ROOT / ".github" / "workflows" / "evo-acts.yml").read_text(encoding="utf-8")
        self.assertEqual(re.findall(r"(?m)^  ([a-z]+):\n    (?:if|needs): (.*)$", text),
                         [("measure", "inputs.experiments == ''"), ("build", "inputs.experiments != ''"),
                          ("play", "build"), ("findings", "play")])

    @unittest.skipUnless(HAVE_YAML, "needs PyYAML")
    def test_the_findings_job_shows_what_it_has_and_fails_when_a_tool_does(self):
        workflow = yaml.safe_load((ROOT / ".github" / "workflows" / "evo-acts.yml").read_text(encoding="utf-8"))
        job = workflow["jobs"]["findings"]
        step = next(step for step in job["steps"] if "--gather" in step.get("run", ""))
        shell = step.get("shell") or next((of["defaults"]["run"]["shell"] for of in (job, workflow)
                                           if "shell" in of.get("defaults", {}).get("run", {})), None)
        command = {None: ["bash", "-e"], "bash": ["bash", "--noprofile", "--norc", "-eo", "pipefail"]}[shell]
        for gathered, told, passes in ((0, 0, True), (1, 0, False), (0, 1, False)):
            with self.subTest(gathered=gathered, told=told), tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                (root / "bin").mkdir()
                (root / "bin" / "python3").write_text(
                    "#!/bin/sh\n"
                    'case "$*" in\n'
                    "*experiments.py*) mkdir -p dist/all/runs/open; echo table > dist/all/findings.md\n"
                    f"  echo exact-findings > dist/all/findings.jsonl; exit {gathered};;\n"
                    f"*fates.py*) echo fates-of-the-worlds; exit {told};;\n"
                    "*) exit 9;;\nesac\n")
                (root / "bin" / "python3").chmod(0o755)
                (root / "step.sh").write_text(step["run"])
                done = subprocess.run([*command, "step.sh"], cwd=root, capture_output=True, text=True, check=False,
                                      env={**os.environ, "PATH": f"{root / 'bin'}:{os.environ['PATH']}",
                                           "EXPERIMENTS": "one.json two", "SECONDS_EACH": "",
                                           "GITHUB_STEP_SUMMARY": str(root / "summary.md")})
                self.assertEqual(done.returncode == 0, passes, done.stdout + done.stderr)
                if told == 0:
                    self.assertIn("exact-findings", done.stdout)
                    self.assertEqual((root / "summary.md").read_text(), "table\nfates-of-the-worlds\n")


class RunnerTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.root = Path(self.directory.name)
        self.program = self.root / "stand_in"
        self.program.write_text(f"#!{sys.executable}\n{STAND_IN}")
        self.program.chmod(self.program.stat().st_mode | stat.S_IXUSR)

    def tearDown(self):
        self.directory.cleanup()

    def run_runner(self, *arguments: str) -> tuple[int, str]:
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            status = runner.main(["--program", str(self.program), "--output", str(self.root / "out"), *arguments])
        return status, out.getvalue()

    def test_every_seed_runs_observed_and_is_summed_up(self):
        status, text = self.run_runner("--seeds", "1-2", "--seconds", "120", "--jobs", "2")
        self.assertEqual(status, 0, text)
        out = self.root / "out"
        census = (out / "seed-2" / "census.txt").read_text()
        self.assertIn(f"--seed 2 --seconds 120 --report 120 --observe {out / 'seed-2'} --graduates --habitat open "
                      "--settle", census)
        runs = [json.loads(line) for line in (out / "runs.jsonl").read_text().splitlines()]
        self.assertEqual([(run["seed"], run["status"], run["returncode"]) for run in runs],
                         [(1, "done", 0), (2, "done", 0)])
        rows = [json.loads(line) for line in (out / "summary.jsonl").read_text().splitlines()]
        self.assertEqual([(row["seed"], row["school"]) for row in rows],
                         [(1, "meadow"), (1, "maze"), (2, "meadow"), (2, "maze")])
        maze_one, maze_two = rows[1], rows[3]
        self.assertEqual((maze_one["living"], maze_one["peak"], maze_one["gone_at"]), (0, 11, 120.0))
        self.assertEqual((maze_two["living"], maze_two["gone_at"]), (13, None))
        self.assertEqual(maze_two["crafts"], ["fire"])
        self.assertEqual(rows[0]["crafts"], [])
        self.assertEqual((rows[0]["births"], rows[0]["starved"], rows[0]["max_generation"]), (4, 2, 5))
        summary = (out / "summary.md").read_text()
        self.assertIn("| 1 | done |", summary)
        self.assertIn("| maze | 1 of 2 | 6.5 |", summary)
        self.assertIn("| meadow | 2 of 2 | 12.5 |", summary)
        self.assertIn("| maze | 1 of 2 | 6.5 |", text)
        self.assertFalse((out / "flows.jsonl").exists())
        self.assertNotIn("Light taken", summary)

    def test_the_world_it_played_stands_beside_the_seeds(self):
        world = ["--graduates", "--settle", "--one-founder", "--habitat", "regions", "--start", "river"]
        status, text = self.run_runner("--seeds", "1-2", "--seconds", "120", "--", *world)
        self.assertEqual(status, 0, text)
        self.assertEqual(json.loads((self.root / "out" / "setup.json").read_text()),
                         {"world": world, "seeds": [1, 2], "seconds": 120})

    def test_runs_of_flow_sum_their_ledgers_into_flows(self):
        status, text = self.run_runner("--seeds", "1-2", "--seconds", "120", "--", "--ecology", "flow")
        self.assertEqual(status, 0, text)
        out = self.root / "out"
        flows = [json.loads(line) for line in (out / "flows.jsonl").read_text().splitlines()]
        self.assertEqual([(row["seed"], row["light"], row["eaten"], row["caught"]) for row in flows],
                         [(1, 1000.0, 11.0, 1.0), (2, 1000.0, 12.0, 1.0)])
        self.assertAlmostEqual(flows[0]["efficiency_grazers"], 0.011)
        self.assertAlmostEqual(flows[1]["efficiency_hunters"], 1 / 12)
        self.assertIn("| 1 | 1000 | 11 | 1.0 | 1.10% | 9.09% |", (out / "summary.md").read_text())

    def test_runs_that_share_sum_their_gifts_to_kin_and_to_friends(self):
        status, text = self.run_runner("--seeds", "3-4", "--seconds", "120", "--", "--bonds", "--acts", "share")
        self.assertEqual(status, 0, text)
        out = self.root / "out"
        gifts = [json.loads(line) for line in (out / "gifts.jsonl").read_text().splitlines()]
        self.assertEqual(gifts, [{"seed": 3, "to_kin": 6, "energy_to_kin": 3.0, "to_friends": 4,
                                  "energy_to_friends": 0.5},
                                 {"seed": 4, "to_kin": 8, "energy_to_kin": 3.0, "to_friends": 4,
                                  "energy_to_friends": 0.5}])
        self.assertIn("| 4 | 8 | 3.0 | 4 | 0.5 |", (out / "summary.md").read_text())
        self.assertEqual(self.run_runner("--seeds", "3-4", "--seconds", "120")[0], 0)
        self.assertFalse((out / "gifts.jsonl").exists())

    def test_a_second_run_into_the_same_directory_keeps_nothing_of_the_first(self):
        self.run_runner("--seeds", "1", "--seconds", "120", "--", "--ecology", "flow")
        out = self.root / "out"
        (out / "seed-1" / "ground.jsonl").write_text("{}\n", encoding="utf-8")
        status, text = self.run_runner("--seeds", "1", "--seconds", "120")
        self.assertEqual(status, 0, text)
        self.assertEqual([path.name for path in (out / "seed-1").glob("*.jsonl")], ["tribes.jsonl"])
        self.assertFalse((out / "flows.jsonl").exists())

    def test_a_seed_that_fails_the_second_time_reports_nothing_of_the_first(self):
        self.assertEqual(self.run_runner("--seeds", "1", "--seconds", "120")[0], 0)
        out = self.root / "out"
        self.assertNotEqual((out / "summary.jsonl").read_text(encoding="utf-8"), "")
        self.program.write_text(f"#!{sys.executable}\nimport sys\nsys.exit(3)\n", encoding="utf-8")
        self.assertEqual(self.run_runner("--seeds", "1", "--seconds", "120")[0], 1)
        self.assertEqual(json.loads((out / "runs.jsonl").read_text(encoding="utf-8"))["status"], "failed")
        self.assertEqual((out / "summary.jsonl").read_text(encoding="utf-8"), "")

    def test_running_one_seed_again_leaves_the_files_of_the_others(self):
        self.run_runner("--seeds", "1-2", "--seconds", "120")
        kept = self.root / "out" / "seed-1" / "tribes.jsonl"
        before = kept.read_text(encoding="utf-8")
        self.assertEqual(self.run_runner("--seeds", "2", "--seconds", "120")[0], 0)
        self.assertEqual(kept.read_text(encoding="utf-8"), before)

    def test_the_last_line_keeps_food_fires_and_genes(self):
        directory = Path(self.enterContext(tempfile.TemporaryDirectory()))
        lines = [{"tick": 60, "seconds": 1.0, "tribe": tribe, "school": school, "role": "grazer",
                  "living": living, "births": 0, "founded": 0, "starved": 0, "aged": 0, "caught": 0,
                  "max_generation": 1, "eaten": eaten, "fires": fires, "size": size, "size_spread": spread,
                  "elongation": 1.0, "boldness": 1.0, "curiosity": 0.25, "sociability": 1.0,
                  "time_constant": 1.0, "mutation_chance": 1.0, "mutation_strength": strength}
                 for tribe, school, living, eaten, fires, size, spread, strength in
                 ((0, "meadow", 10, 100, 2, 1.0, 0.1, 1.0), (1, "maze", 30, 50, 1, 2.0, 0.3, 2.0))]
        (directory / "tribes.jsonl").write_text("".join(json.dumps(line) + "\n" for line in lines))
        rows = runner.summarize_seed(directory)
        self.assertEqual([(row["eaten"], row["fires"], row["size"]) for row in rows], [(100, 2, 1.0), (50, 1, 2.0)])
        import distill  # noqa: PLC0415
        values = distill.seed_quantities([{"seed": 1, "status": "done"}], [{"seed": 1, **row} for row in rows])
        self.assertEqual((values["eaten"], values["fires"], values["size_spread"]), ([150.0], [3.0], [0.3]))
        self.assertEqual((values["size"], values["mutation_strength"]), ([1.75], [1.75]))

    def test_a_last_line_cut_anywhere_is_left_out_and_an_earlier_one_is_refused(self):
        path = Path(self.enterContext(tempfile.TemporaryDirectory())) / "tribes.jsonl"
        whole = [{"seconds": 1.0}, {"school": "kamp \u00e9\u00e9n", "flows": {"light": 2.5}}]
        first, last = (json.dumps(row, ensure_ascii=False).encode() for row in whole)
        for kept in range(len(last)):
            path.write_bytes(first + b"\n" + last[:kept])
            self.assertEqual(runner.read_recording(path), whole[:1], kept)
        for end in (b"", b"\n"):
            path.write_bytes(first + b"\n" + last + end)
            self.assertEqual(runner.read_recording(path), whole)
        path.write_bytes(first[:5])
        self.assertEqual(runner.read_recording(path), [])
        for broken in (first[:5] + b"\n" + last + b"\n", first + b"\n" + last[:5] + b"\n"):
            path.write_bytes(broken)
            with self.assertRaises(ValueError):
                runner.read_recording(path)

    def test_a_stopped_seed_keeps_its_whole_lines_of_every_recording(self):
        world = ["--ecology", "flow", "--acts", "share"]
        self.assertEqual(self.run_runner("--seeds", "3-4", "--seconds", "120", "--", *world)[0], 0)
        out = self.root / "out"
        for name in ("tribes", "ledger", "gifts"):
            path = out / "seed-4" / f"{name}.jsonl"
            path.write_bytes(path.read_bytes()[:-20])
        runner.write_summary(out, [runner.Run(3, "done", 1.0, 0), runner.Run(4, "timeout", 1.0, None)])
        rows = {name: [json.loads(line) for line in (out / f"{name}.jsonl").read_text().splitlines()]
                for name in ("summary", "flows", "gifts")}
        self.assertEqual([(row["seed"], row["school"], row["living"]) for row in rows["summary"]],
                         [(3, "meadow", 14), (3, "maze", 0), (4, "meadow", 15), (4, "maze", 15)])
        self.assertEqual([(row["seed"], row["eaten"]) for row in rows["flows"]], [(3, 13.0), (4, 14.0)])
        self.assertEqual([(row["seed"], row["to_kin"]) for row in rows["gifts"]], [(3, 6), (4, 4)])
        self.assertIn("| 4 | timeout |", (out / "summary.md").read_text())

    def test_a_crash_in_the_first_line_of_every_recording_leaves_the_other_seeds_whole(self):
        self.program.write_text(self.program.read_text().replace("lines = []\n", """lines = []
if seed == 3:
    for name in ("tribes", "ledger", "gifts"):
        (directory / f"{name}.jsonl").write_text('{"seconds": 60.0, "tri')
    sys.exit(3)
""", 1))
        status, text = self.run_runner("--seeds", "2-4", "--seconds", "120", "--", "--ecology", "flow",
                                       "--acts", "share")
        self.assertEqual(status, 1, text)
        self.assertIn("seed 3 failed", text)
        out = self.root / "out"
        rows = {name: [json.loads(line) for line in (out / f"{name}.jsonl").read_text().splitlines()]
                for name in ("summary", "flows", "gifts")}
        self.assertEqual([(row["seed"], row["school"], row["living"], row["births"]) for row in rows["summary"]],
                         [(2, "meadow", 13, 4), (2, "maze", 13, 4), (4, "meadow", 15, 4), (4, "maze", 15, 4)])
        self.assertEqual([(row["seed"], row["light"], row["eaten"]) for row in rows["flows"]],
                         [(2, 1000.0, 12.0), (3, 0.0, 0.0), (4, 1000.0, 14.0)])
        self.assertEqual([(row["seed"], row["to_kin"]) for row in rows["gifts"]], [(2, 4), (3, 0), (4, 8)])
        self.assertRegex((out / "summary.md").read_text(), r"\| 3 \| failed \| [0-9.]+ \| \| \| \| \| \| \|")
        self.assertEqual(json.loads((out / "setup.json").read_text())["seeds"], [2, 3, 4])

    def test_a_tribe_whose_end_was_cut_off_is_not_called_gone(self):
        self.assertEqual(self.run_runner("--seeds", "3", "--seconds", "120")[0], 0)
        directory = self.root / "out" / "seed-3"
        path = directory / "tribes.jsonl"
        self.assertEqual([tribe["gone_at"] for tribe in runner.summarize_seed(directory)], [None, 120.0])
        lines = path.read_bytes().splitlines(keepends=True)
        self.assertEqual((json.loads(lines[4])["school"], json.loads(lines[4])["living"]), ("maze", 0))
        path.write_bytes(b"".join(lines[:4]) + lines[4][:-2])
        self.assertEqual([(tribe["school"], tribe["living"], tribe["seconds"], tribe["gone_at"], tribe["births"])
                          for tribe in runner.summarize_seed(directory)],
                         [("meadow", 14, 120.0, None, 4), ("maze", 13, 60.0, None, 2)])

    def test_world_options_replace_the_release_world(self):
        status, text = self.run_runner("--seeds", "4", "--seconds", "60", "--", "--habitat", "maze")
        self.assertEqual(status, 0, text)
        census = (self.root / "out" / "seed-4" / "census.txt").read_text()
        self.assertTrue(census.rstrip().endswith("--habitat maze"), census)

    def test_a_failed_or_hung_run_is_reported_and_the_rest_summed_up(self):
        status, text = self.run_runner("--seeds", "12-14", "--seconds", "60", "--limit", "3")
        self.assertEqual(status, 1, text)
        runs = [json.loads(line) for line in (self.root / "out" / "runs.jsonl").read_text().splitlines()]
        self.assertEqual([(run["seed"], run["status"]) for run in runs],
                         [(12, "done"), (13, "failed"), (14, "timeout")])
        self.assertEqual(runs[1]["returncode"], 3)
        self.assertIn("seed 13 failed", text)
        self.assertIn("seed 14 timeout", text)
        self.assertIn("| 14 | timeout |", (self.root / "out" / "summary.md").read_text())

    def test_invalid_input_is_refused(self):
        self.assertEqual(self.run_runner("--seeds", "3-1")[0], 2)
        self.assertEqual(self.run_runner("--jobs", "0")[0], 2)
        missing = runner.main(["--program", str(self.root / "missing"), "--output", str(self.root / "out")])
        self.assertEqual(missing, 2)
        self.assertFalse((self.root / "out").exists())


if __name__ == "__main__":
    unittest.main()
