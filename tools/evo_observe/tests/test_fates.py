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

    def test_the_first_ten_minutes_count_every_minute_and_none_after(self):
        def minute(tribe: int, number: int, living: int, births: int, eaten: int) -> dict:
            return {**tribe_rows(tribe, [living])[0], "tick": 600 * number, "seconds": 60.0 * number + 1e-5,
                    "births": births, "eaten": eaten}

        output = write_world(self.root / "open", {1: [[20], [10]]})
        rows = []
        for number in range(1, 21):
            first = number <= 10
            rows += [minute(0, number, 20, 1 if first else 9, 10 * number if first else 900),
                     minute(1, number, 10 if number < 15 else 0, 2 if first else 0, 3 * number if first else 30)]
        (output / "seed-1" / "tribes.jsonl").write_text(lines(rows))
        text = fates.report([output])
        self.assertIn("| 1 | meadow |  | 20 20 | 0 0 | 100 |", text)
        self.assertIn("| 1 | maze | 15 | 10 0 | 0 0 | 20 |", text)
        self.assertIn("since minute 15 (median; 15 to 15): meadow 1.", text)
        self.assertIn("| births | 5.00 | 20.00 | 0 | 1 | 1 |", text)
        self.assertIn("| eaten | 50.00 | 30.00 | 1 | 0 | 1 |", text)

    def test_the_start_tells_who_was_ahead_and_who_made_more_of_its_food(self):
        def world(seed: int, tribes: list[list[tuple[int, int, int]]]) -> list[dict]:
            return [{**tribe_rows(tribe, [living])[0], "tick": 600 * number, "seconds": 60.0 * number + 1e-5,
                     "births": births, "eaten": eaten}
                    for tribe, minutes in enumerate(tribes)
                    for number, (living, births, eaten) in enumerate(minutes, start=1)]

        output = write_world(self.root / "open", {1: [[1], [1]], 2: [[1], [1]]})
        for seed, tribes in ((1, [[(20, 4, 10), (30, 2, 40)], [(10, 1, 10), (10, 1, 20)]]),
                             (2, [[(10, 2, 10), (20, 4, 60)], [(14, 5, 10), (8, 5, 20)]])):
            (output / f"seed-{seed}" / "tribes.jsonl").write_text(lines(world(seed, tribes)))
        text = fates.report([output])
        self.assertIn("| The start | meadow | maze |", text)
        self.assertIn("| Living at minute 1 | 15.0 (1) | 12.0 (1) |", text)
        self.assertIn("| Living at minute 2 | 25.0 (2) | 9.0 (0) |", text)
        self.assertIn("| Children per 100 eaten, to minute 2 | 12.0 (1) | 30.0 (1) |", text)
        self.assertNotIn("minute 5", text)
        self.assertIn("How often another tribe became the largest, minute by minute: 0 on seed 1, 1 on seed 2.", text)

    def test_a_tie_does_not_change_who_is_the_largest(self):
        world = fates.worlds_of(write_world(self.root / "open", {1: [[8, 9, 5, 9], [9, 9, 9, 5]]}))[0]
        self.assertEqual(fates.changes_of_lead(world), 1)

    def test_hunters_are_counted_apart_and_make_no_tribe_and_no_founder(self):
        output = write_world(self.root / "line", {1: [[5, 12]]})
        hunters = [{key: value for key, value in row.items() if key not in ("knowing", "diligence", "territory")}
                   | {"role": "hunter"} for row in tribe_rows(0, [9, 4])]
        with (output / "seed-1" / "tribes.jsonl").open("a") as rows:
            rows.write(lines(hunters))
        with (output / "seed-1" / "lineage.jsonl").open("a") as lineage:
            lineage.write(lines([{"event": "present", "role": "hunter", "id": number} for number in range(1, 9)]))
        text = fates.report([output])
        self.assertIn("| line | 1 | 1.00 | 12.0 | 200 | 20 | 2 | 4 | 6 | 4.0 | 0.0 | 2.0 |", text)
        self.assertIn("| Died out | 0 |  |", text)

    def test_a_line_that_starts_at_the_river_has_it_in_sight_from_the_start(self):
        events = [{"tick": 0, "kind": "reached", "place": "meadow"}, {"tick": 2400, "kind": "crossed"}]
        output = write_world(self.root / "line-river", {4: [[5, 12]]}, events)
        world = ["--graduates", "--settle", "--one-founder", "--habitat", "regions", "--start", "river"]
        (output / "setup.json").write_text(json.dumps({"world": world, "seeds": [4], "seconds": 1200}) + "\n")
        text = fates.report([output])
        self.assertIn("| ACROSS | 1 | 4.0 |", text)
        self.assertIn("| RIVER | 1 | 0.0 |", text)

    def test_a_map_without_regions_has_no_river_step(self):
        events = [{"tick": 2400, "kind": "crossed"}]
        output = write_world(self.root / "river-map", {4: [[5, 12]]}, events)
        world = ["--graduates", "--settle", "--one-founder", "--habitat", "river"]
        (output / "setup.json").write_text(json.dumps({"world": world, "seeds": [4], "seconds": 1200}) + "\n")
        text = fates.report([output])
        self.assertIn("| ACROSS | 1 | 4.0 |", text)
        self.assertIn("| 4 |  | 4.0 |", text)
        self.assertNotIn("RIVER", text)

    def test_a_large_world_whose_river_nobody_saw_counts_none(self):
        output = write_world(self.root / "line-maze", {4: [[5, 12]]})
        world = ["--one-founder", "--habitat", "regions", "--start", "maze"]
        (output / "setup.json").write_text(json.dumps({"world": world, "seeds": [4], "seconds": 1200}) + "\n")
        self.assertIn("| RIVER | 0 |  |", fates.report([output]))

    def test_seeds_that_did_not_finish_are_named_also_when_none_did(self):
        some = write_world(self.root / "some", {1: [[30], [20]]})
        none = write_world(self.root / "none", {})
        for output, seeds in ((some, {2: "timeout"}), (none, {1: "failed", 3: "missing"})):
            with (output / "runs.jsonl").open("a") as runs:
                runs.write(lines([{"seed": seed, "status": status, "wall_seconds": 9.0, "returncode": None}
                                  for seed, status in seeds.items()]))
        text = fates.report([some, none])
        self.assertIn("| some | 1 | 2.00 |", text)
        self.assertIn("| none | 0 |  |", text)
        self.assertIn("## some\n\nNot finished: seed 2 (timeout).\n", text)
        self.assertIn("## none\n\nNo seed finished: seed 1 (failed), seed 3 (missing).\n", text)

    def test_worlds_of_two_batches_with_the_same_name_are_both_reported(self):
        for batch in ("before", "after"):
            (self.root / batch).mkdir()
        before = write_world(self.root / "before" / "open", {1: [[30], [20]]})
        after = write_world(self.root / "after" / "open", {1: [[31], [22]]})
        text = fates.report([before, after])
        self.assertIn(" | 2.00 | 50.0 |", text)
        self.assertIn(" | 2.00 | 53.0 |", text)

    def test_only_folders_of_the_same_name_are_told_apart_and_one_given_twice_is_one_world(self):
        paths = [self.root / "before" / "open", self.root / "after" / "open", self.root / "after" / "line"]
        names = fates.names_of([*paths, self.root / "before" / ".." / "before" / "open"])
        self.assertEqual(names, dict(zip(paths, ("before/open", "after/open", "line"))))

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
