"""Tests of tools/evo_observe/pace.py on a small observed run written by hand.

Run: python3 -B -m unittest discover -s tools/evo_observe/tests -v   (CTest: kinetra_evo_observe_seeds)
"""

from __future__ import annotations

import io
import json
import sys
import tempfile
import unittest
from contextlib import redirect_stderr
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "evo_observe"))

import pace  # noqa: E402

# Ten ticks to the second keeps the arithmetic by hand.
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
            {"tick": 800, "event": "died", "id": 9},  # A hunter's death leaves the line's count alone.
        ]
        events = [
            {"tick": 100, "kind": "camp_founded"},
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
        self.assertEqual(found.steps["HUT"], (90.0, 3))  # the first hut, not the second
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

    def test_seeds_are_read_in_order_and_an_empty_output_fails(self):
        for seed in (10, 2):
            write_seed(self.output, seed, [creature(0, "present", 1)], [], [])
        self.assertEqual([found.seed for found in pace.paces(self.output)], [2, 10])
        with tempfile.TemporaryDirectory() as empty, redirect_stderr(io.StringIO()):
            self.assertEqual(pace.main([empty]), 2)


if __name__ == "__main__":
    unittest.main()
