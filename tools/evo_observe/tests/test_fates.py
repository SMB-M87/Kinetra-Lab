from __future__ import annotations

import io
import json
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "evo_observe"))

import fates  # noqa: E402

SCHOOLS = ("meadow", "maze")


def lines(rows: list[dict]) -> str:
    return "".join(json.dumps(row) + "\n" for row in rows)


def tribe_rows(tribe: int, living: list[int], fire: int = 0) -> list[dict]:
    return [{"tick": 6000 * (index + 1), "seconds": 600.0 * (index + 1) + 1e-5, "tribe": tribe,
             "school": SCHOOLS[tribe], "role": "grazer", "living": count, "births": 10 * (tribe + 1), "founded": 0,
             "starved": 1, "aged": 2, "caught": 3, "energy": 1.5, "eaten": 100 * (index + 1), "diligence": 0.5,
             "territory": 64, "knowing": {"fire": min(fire, count)}} for index, count in enumerate(living)]


def write_world(output: Path, seeds: dict[int, list[list[int]]], events: list[dict] | None = None,
                census: str = "", fire: int = 0) -> Path:
    output.mkdir()
    (output / "runs.jsonl").write_text(lines([{"seed": seed, "status": "done", "wall_seconds": 2.0, "returncode": 0}
                                              for seed in seeds]))
    for seed, tribes in seeds.items():
        directory = output / f"seed-{seed}"
        directory.mkdir()
        rows = [row for tribe, living in enumerate(tribes) for row in tribe_rows(tribe, living, fire)]
        founders = 1 if len(tribes) == 1 else 12
        (directory / "run.json").write_text(json.dumps({"seed": seed, "tick_seconds": 0.1}))
        (directory / "tribes.jsonl").write_text(lines(sorted(rows, key=lambda row: row["tick"])))
        (directory / "lineage.jsonl").write_text(lines([{"event": "present", "role": "grazer", "id": number}
                                                        for number in range(founders)]))
        (directory / "events.jsonl").write_text(lines(events or []))
        (directory / "census.txt").write_text(census)
    return output


class FateTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.root = Path(self.temporary.name)

    def tearDown(self):
        self.temporary.cleanup()

    def test_the_tribe_left_alone_lasted_and_the_other_is_gone_at_its_first_empty_minute(self):
        world = fates.worlds_of(write_world(self.root / "open", {1: [[30, 40, 50], [20, 0, 0]]}))[0]
        self.assertEqual(world.lasting.school, "meadow")
        self.assertIsNone(world.lasting.gone_at)
        self.assertAlmostEqual(world.tribes[1].gone_at, 1200, 3)

    def test_a_tribe_that_comes_back_is_not_gone(self):
        world = fates.worlds_of(write_world(self.root / "open", {1: [[30, 40], [0, 5]]}))[0]
        self.assertIsNone(world.tribes[1].gone_at)
        self.assertIsNone(world.lasting)

    def test_the_first_ten_minutes_set_the_lasting_tribe_apart_seed_by_seed(self):
        text = fates.report([write_world(self.root / "open", {1: [[30, 40], [20, 0]], 2: [[25, 0], [10, 60]],
                                                              3: [[25, 9], [10, 60]]}, fire=10)])
        self.assertIn("| open | 3 | 1.33 | 56.3 |", text)
        self.assertIn("| 1 | maze | 20 | 20 0 | 10 0 | 40 | 2 | 4 | 6 | 200 |", text)
        self.assertIn("Alone at the end on 2 of 3 seeds, since minute 20 (median; 20 to 20): maze 1, meadow 1.", text)
        self.assertIn("| living | 20.00 | 22.50 | 1 | 1 | 2 |", text)
        self.assertIn("| births | 116.67 | 70.00 | 1 | 1 | 2 |", text)

    def test_one_family_reaches_its_steps_at_their_first_time(self):
        events = [{"tick": 600, "kind": "reached", "place": "maze"}, {"tick": 900, "kind": "reached", "place": "river"},
                  {"tick": 1200, "kind": "fire_lit"}, {"tick": 1800, "kind": "fire_lit"},
                  {"tick": 2400, "kind": "crossed"}, {"tick": 3000, "kind": "built", "craft": "building"},
                  {"tick": 3600, "kind": "craft_found", "craft": "wheel"},
                  {"tick": 9000, "kind": "built", "craft": "smelting"}]
        text = fates.report([write_world(self.root / "line", {4: [[5, 12]], 5: [[7, 0]]}, events,
                                         "Mining: 0\nFirst cart made at 420.00 s\n")])
        for row in ("| RIVER | 2 | 1.5 |", "| FIRE | 2 | 2.0 |", "| ACROSS | 2 | 4.0 |", "| HUT | 2 | 5.0 |", "| FIELD | 0 |  |",
                    "| CART | 2 | 7.0 |", "| KILN | 2 | 15.0 |", "| Died out | 1 |  |",
                    "| 4 | 1.5 | 2.0 | 4.0 | 5.0 |  | 7.0 | 15.0 |  |  | 12 at 20 | 12 |  |",
                    "| 5 | 1.5 | 2.0 | 4.0 | 5.0 |  | 7.0 | 15.0 |  |  | 7 at 10 | 0 | 20 |"):
            self.assertIn(row, text)

    def test_a_failed_seed_is_left_out_and_a_folder_without_runs_refused(self):
        output = write_world(self.root / "open", {1: [[30], [20]]})
        with (output / "runs.jsonl").open("a") as runs:
            runs.write(json.dumps({"seed": 2, "status": "timeout", "wall_seconds": 9.0, "returncode": None}) + "\n")
        out, error = io.StringIO(), io.StringIO()
        with redirect_stdout(out), redirect_stderr(error):
            self.assertEqual(fates.main([str(output)]), 0)
            self.assertEqual(fates.main([str(output), str(self.root)]), 2)
        self.assertIn("| open | 1 | 2.00 | 50.0 |", out.getvalue())
        self.assertIn(str(self.root), error.getvalue())


if __name__ == "__main__":
    unittest.main()
