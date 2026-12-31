from __future__ import annotations

import io
import json
import shutil
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "evo_observe"))

import pace  # noqa: E402

TICK = 0.1


def write_seed(output: Path, seed: int, lineage: list[dict], events: list[dict], tribes: list[dict]) -> None:
    directory = output / f"seed-{seed}"
    directory.mkdir(parents=True)
    (directory / "run.json").write_text(json.dumps({"seed": seed, "tick_seconds": TICK}), encoding="utf-8")
    for name, lines in (("lineage", lineage), ("events", events), ("tribes", tribes)):
        (directory / f"{name}.jsonl").write_text("".join(json.dumps(line) + "\n" for line in lines), encoding="utf-8")


def creature(tick: int, event: str, id: int, generation: int = 0, role: str = "grazer") -> dict:
    return {"tick": tick, "event": event, "id": id, "role": role, "generation": generation}


class PaceTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.output = Path(self.temporary.name)

    def tearDown(self):
        self.temporary.cleanup()

    def test_a_line_that_climbs_reaches_each_step_with_its_front_generation(self):
        lineage = [
            creature(0, "present", 1),
            creature(0, "present", 9, role="hunter"),
            creature(50, "born", 2, 1),
            creature(300, "born", 3, 2),
            creature(700, "born", 4, 3),
            {"tick": 800, "event": "died", "id": 9},
        ]
        events = [
            {"tick": 100, "kind": "camp_founded"},
            {"tick": 200, "kind": "rule_changed", "rule": "food", "value": 2, "own": 1},
            {"tick": 400, "kind": "craft_found", "craft": "fire"},
            {"tick": 400, "kind": "fire_lit"},
            {"tick": 900, "kind": "built", "craft": "building"},
            {"tick": 950, "kind": "built", "craft": "building"},
            {"tick": 3000, "kind": "built", "craft": "smelting"},
        ]
        tribes = [
            {"seconds": 60.0000031, "role": "grazer", "living": 3},
            {"seconds": 60.0000031, "role": "hunter", "living": 1},
            {"seconds": 240.0, "role": "grazer", "living": 4},
        ]
        write_seed(self.output, 3, lineage, events, tribes)
        [found] = pace.paces(self.output)
        self.assertEqual(found.steps["CHILD"], (5.0, 1))
        self.assertEqual(found.steps["CAMP"], (10.0, 1))
        self.assertEqual(found.steps["FIRE"], (40.0, 2))
        self.assertEqual(found.steps["HUT"], (90.0, 3))
        self.assertNotIn("FIELD", found.steps)
        self.assertIsNone(found.died_out)
        self.assertEqual((found.living, found.max_generation), (4, 3))
        self.assertEqual(found.living_at, {1: 3, 4: 4})
        text = pace.report([found])
        self.assertIn("| 3 | 5 s (gen 1) | 10 s (gen 1) | 40 s (gen 2) | 90 s (gen 3) | — | 3 | 4 | — |", text)
        self.assertIn("- FIRE before the first night (240 s): 1 of 1 seeds", text)
        self.assertIn("- HUT within 600 s: 1 of 1 seeds", text)
        self.assertIn("- FIELD: 0 of 1 seeds", text)

    def test_a_line_that_dies_out_says_when_and_late_steps_miss_their_marks(self):
        lineage = [
            creature(0, "present", 1),
            creature(20, "born", 2, 1),
            {"tick": 900, "event": "died", "id": 1},
            {"tick": 3100, "event": "died", "id": 2},
        ]
        events = [{"tick": 2500, "kind": "fire_lit"}]
        write_seed(self.output, 1, lineage, events, [])
        [found] = pace.paces(self.output)
        self.assertEqual(found.died_out, 310.0)
        text = pace.report([found])
        self.assertIn("died out at 310 s", text)
        self.assertIn("- FIRE before the first night (240 s): 0 of 1 seeds", text)
        self.assertIn("- HUT within 600 s: 0 of 1 seeds", text)

    def test_a_cut_last_line_is_left_out_and_a_broken_earlier_one_is_refused(self):
        lineage = [creature(0, "present", 1), creature(50, "born", 2, 1)]
        events = [{"tick": 100, "kind": "camp_founded"}]
        tribes = [{"seconds": 60.0, "role": "grazer", "living": 2}]
        for seed in (1, 2):
            write_seed(self.output, seed, lineage, events, tribes)
        extra = {"lineage": creature(70, "born", 3, 2), "events": {"tick": 200, "kind": "fire_lit"},
                 "tribes": {"seconds": 240.0, "role": "grazer", "living": 3}}
        for name, line in extra.items():
            with (self.output / "seed-2" / f"{name}.jsonl").open("a", encoding="utf-8") as file:
                file.write(json.dumps(line)[:-4])
        printed = io.StringIO()
        with redirect_stdout(printed):
            self.assertEqual(pace.main([str(self.output)]), 0)
        for seed in (1, 2):
            self.assertIn(f"| {seed} | 5 s (gen 1) | 10 s (gen 1) | — | — | — | 2 | — | — | 2 living, gen 1 |",
                          printed.getvalue())
        for name in extra:
            path = self.output / "seed-2" / f"{name}.jsonl"
            cut = path.read_bytes()
            path.write_bytes(cut + b"\n")
            with self.subTest(name), self.assertRaises(ValueError):
                pace.main([str(self.output)])
            path.write_bytes(cut)

    def test_a_whole_last_line_counts_without_its_line_end(self):
        write_seed(self.output, 1, [creature(0, "present", 1), creature(120, "died", 1)],
                   [{"tick": 50, "kind": "camp_founded"}, {"tick": 100, "kind": "fire_lit"}],
                   [{"seconds": 60.0, "role": "grazer", "living": 7}])
        for path in (self.output / "seed-1").glob("*.jsonl"):
            path.write_bytes(path.read_bytes().removesuffix(b"\n"))
        printed = io.StringIO()
        with redirect_stdout(printed):
            self.assertEqual(pace.main([str(self.output)]), 0)
        self.assertIn("| 1 | — | 5 s (gen 0) | 10 s (gen 0) | — | — | 7 | — | — | died out at 12 s |",
                      printed.getvalue())

    def test_a_seed_stopped_in_its_first_lines_is_a_row_without_steps(self):
        write_seed(self.output, 1, [creature(0, "present", 1)], [{"tick": 50, "kind": "camp_founded"}], [])
        write_seed(self.output, 2, [], [], [])
        for name, start in (("lineage", b'{"tick":0,"ev'), ("events", b"{"), ("tribes", b"")):
            (self.output / "seed-2" / f"{name}.jsonl").write_bytes(start)
        printed = io.StringIO()
        with redirect_stdout(printed):
            self.assertEqual(pace.main([str(self.output)]), 0)
        self.assertIn("| 1 | — | 5 s (gen 0) | — | — | — | — | — | — | 1 living, gen 0 |", printed.getvalue())
        self.assertIn("| 2 | — | — | — | — | — | — | — | — | 0 living, gen 0 |", printed.getvalue())
        self.assertIn("- CAMP: 1 of 2 seeds", printed.getvalue())

    def test_seeds_are_read_in_order_and_an_empty_output_fails(self):
        for seed in (10, 2):
            write_seed(self.output, seed, [creature(0, "present", 1)], [], [])
        self.assertEqual([found.seed for found in pace.paces(self.output)], [2, 10])
        with tempfile.TemporaryDirectory() as empty, redirect_stderr(io.StringIO()):
            self.assertEqual(pace.main([empty]), 2)


class PaceContractTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.output = Path(self.temporary.name)

    def tearDown(self):
        self.temporary.cleanup()

    def found(self, lineage: list[dict], events: list[dict] = (), tribes: list[dict] = ()) -> pace.Pace:
        write_seed(self.output, 1, lineage, list(events), list(tribes))
        [found] = pace.paces(self.output)
        return found

    def test_only_a_lit_fire_is_fire_and_only_what_is_built_is_a_hut_or_a_field(self):
        found = self.found(
            [creature(0, "present", 1)],
            [
                {"tick": 100, "kind": "craft_found", "craft": "fire"},
                {"tick": 200, "kind": "craft_found", "craft": "building"},
                {"tick": 250, "kind": "craft_found", "craft": "farming"},
                {"tick": 300, "kind": "fire_lit"},
                {"tick": 400, "kind": "built", "craft": "building"},
                {"tick": 500, "kind": "built", "craft": "farming"},
            ],
        )
        self.assertEqual(found.steps["FIRE"], (30.0, 0))
        self.assertEqual(found.steps["HUT"], (40.0, 0))
        self.assertEqual(found.steps["FIELD"], (50.0, 0))

    def test_a_hunter_born_is_no_child_of_the_line_and_no_part_of_its_front(self):
        found = self.found(
            [
                creature(0, "present", 1),
                creature(0, "present", 9, role="hunter"),
                creature(10, "born", 10, 5, role="hunter"),
                creature(80, "born", 2, 1),
            ],
            [{"tick": 50, "kind": "camp_founded"}],
        )
        self.assertEqual(found.steps["CHILD"], (8.0, 1))
        self.assertEqual(found.steps["CAMP"], (5.0, 0))
        self.assertEqual((found.living, found.max_generation), (2, 1))

    def test_a_birth_in_the_tick_its_parent_dies_keeps_the_line_alive(self):
        found = self.found(
            [
                creature(0, "present", 1),
                {"tick": 100, "event": "died", "id": 1},
                creature(100, "born", 2, 1),
            ]
        )
        self.assertEqual(found.living, 1)
        self.assertIsNone(found.died_out)
        self.assertIn("1 living, gen 1", pace.report([found]))

    def test_a_run_that_ends_between_minutes_counts_no_minute_it_did_not_observe(self):
        minutes = [{"seconds": 60.0000031 * minute, "role": "grazer", "living": minute} for minute in range(1, 11)]
        end = {"seconds": 630.0, "role": "grazer", "living": 99}
        found = self.found([creature(0, "present", 1)], tribes=minutes + [end])
        self.assertEqual(found.living_at[10], 10)
        shutil.rmtree(self.output / "seed-1")
        found = self.found(
            [creature(0, "present", 1)], tribes=minutes[:9] + [{"seconds": 570.0, "role": "grazer", "living": 99}]
        )
        self.assertNotIn(10, found.living_at)

    def test_the_marks_hold_at_their_second_and_move_with_night_and_deadline(self):
        write_seed(
            self.output,
            1,
            [creature(0, "present", 1)],
            [{"tick": 2400, "kind": "fire_lit"}, {"tick": 6000, "kind": "built", "craft": "building"}],
            [],
        )
        write_seed(
            self.output,
            2,
            [creature(0, "present", 1)],
            [{"tick": 2401, "kind": "fire_lit"}, {"tick": 6001, "kind": "built", "craft": "building"}],
            [],
        )
        text = pace.report(pace.paces(self.output))
        self.assertIn("- FIRE before the first night (240 s): 1 of 2 seeds", text)
        self.assertIn("- HUT within 600 s: 1 of 2 seeds", text)
        printed = io.StringIO()
        with redirect_stdout(printed):
            self.assertEqual(pace.main([str(self.output), "--night", "239", "--deadline", "601"]), 0)
        self.assertIn("- FIRE before the first night (239 s): 0 of 2 seeds", printed.getvalue())
        self.assertIn("- HUT within 601 s: 2 of 2 seeds", printed.getvalue())


if __name__ == "__main__":
    unittest.main()
