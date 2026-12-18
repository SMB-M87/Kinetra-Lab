"""Tests of tools/evo_observe/night.py on a small observed run written by hand.

Run: python3 -B -m unittest discover -s tools/evo_observe/tests -v   (CTest: kinetra_evo_observe_seeds)
"""

from __future__ import annotations

import io
import json
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "evo_observe"))

import night  # noqa: E402

# Ten ticks to the second; a day of 20 s and a night of 10 s keep the arithmetic by hand.
TICK = 0.1
RUN = {"tick_seconds": TICK, "night": True, "day_seconds": 20.0, "night_seconds": 10.0, "night_shelter": True}


def write_seed(output: Path, seed: int, lineage: list[dict], events: list[dict], run: dict = RUN) -> None:
    directory = output / f"seed-{seed}"
    directory.mkdir(parents=True)
    (directory / "run.json").write_text(json.dumps({"seed": seed, **run}), encoding="utf-8")
    for name, lines in (("lineage", lineage), ("events", events), ("tribes", [])):
        (directory / f"{name}.jsonl").write_text("".join(json.dumps(line) + "\n" for line in lines), encoding="utf-8")


def creature(tick: int, event: str, id: int, role: str = "grazer", generation: int = 0) -> dict:
    return {"tick": tick, "event": event, "id": id, "role": role, "generation": generation}


def died(tick: int, id: int, cause: str) -> dict:
    return {"tick": tick, "event": "died", "id": id, "cause": cause}


class NightTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.output = Path(self.temporary.name)

    def tearDown(self):
        self.temporary.cleanup()

    def test_each_night_counts_the_line_at_dusk_the_caught_and_the_line_at_dawn(self):
        lineage = [
            creature(0, "present", 1),
            creature(0, "present", 2),
            creature(50, "born", 3, generation=1),
            creature(200, "founded", 90, role="hunter"),  # nightfall at 20 s
            creature(250, "born", 4, generation=2),  # born by night
            died(260, 2, "caught"),
            died(270, 3, "starved"),  # no catch
            died(300, 90, "left"),  # dawn at 30 s: a hunter leaving leaves the line alone
            creature(500, "founded", 91, role="hunter"),  # the second night, 50 s
            died(550, 1, "caught"),
            died(551, 4, "caught"),
        ]
        events = [{"tick": 100, "kind": "fire_lit"}, {"tick": 450, "kind": "fire_out"}]
        write_seed(self.output, 4, lineage, events)
        [seed] = night.seeds(self.output)
        first, second = seed.nights
        self.assertEqual((first.falls, first.dawn), (20.0, 30.0))
        self.assertTrue(first.fire)
        self.assertEqual((first.at_dusk, first.born, first.caught, first.at_dawn), (3, 1, 1, 2))
        self.assertEqual((first.hunters, second.hunters), (1, 1))
        self.assertAlmostEqual(first.share_lost(), 1 / 4)
        self.assertFalse(second.fire)  # it went out at 45 s
        self.assertEqual((second.at_dusk, second.caught, second.at_dawn), (2, 2, 0))
        self.assertEqual(seed.pace.died_out, 55.1)

    def test_a_run_without_nights_has_none(self):
        write_seed(self.output, 1, [creature(0, "present", 1)], [], run={"tick_seconds": TICK})
        [seed] = night.seeds(self.output)
        self.assertEqual(seed.nights, [])

    def test_the_report_tells_the_steps_the_nights_and_the_lines_lost(self):
        lineage = [creature(0, "present", 1), creature(0, "present", 2), died(250, 1, "caught")]
        write_seed(self.output, 2, lineage, [{"tick": 100, "kind": "fire_lit"}])
        write_seed(self.output, 5, [creature(0, "present", 7), died(220, 7, "caught")], [])
        printed = io.StringIO()
        with redirect_stdout(printed):
            self.assertEqual(night.main([str(self.output)]), 0)
        text = printed.getvalue()
        self.assertIn("| 2 | 10 s | — | fire, 0 hunters: 2 at dusk, 1 caught, 1 at dawn |", text)
        self.assertIn("| 5 | — | — | no fire, 0 hunters: 1 at dusk, 1 caught, 0 at dawn |", text)
        self.assertIn("- FIRE before the first night: 1 of 2", text)
        self.assertIn("- Died out: 1 of 2: seed 5 at 22 s", text)
        self.assertIn("- Night 1, no fire at nightfall: 1 seeds", text)

    def test_a_missing_directory_is_an_error(self):
        self.assertEqual(night.main([str(self.output / "absent")]), 2)


if __name__ == "__main__":
    unittest.main()
