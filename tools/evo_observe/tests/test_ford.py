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

import ford  # noqa: E402

TICK = 0.1


def write_seed(output: Path, seed: int, trips: list[dict]) -> None:
    directory = output / f"seed-{seed}"
    directory.mkdir(parents=True)
    (directory / "run.json").write_text(json.dumps({"seed": seed, "tick_seconds": TICK}), encoding="utf-8")
    (directory / "trips.jsonl").write_text("".join(json.dumps(line) + "\n" for line in trips), encoding="utf-8")


def trip(generation: int, ticks: int, walked: float, shortest: float, ford_name: str = "narrow",
         knew: bool = False) -> dict:
    return {
        "id": generation,
        "generation": generation,
        "tribe": 0,
        "start_tick": 100,
        "end_tick": 100 + ticks,
        "walked": walked,
        "shortest": shortest,
        "ford": ford_name,
        "knew": knew,
    }


class FordTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.output = Path(self.temporary.name)

    def tearDown(self):
        self.temporary.cleanup()

    def test_then_is_the_earliest_and_now_the_latest_generation_with_enough_trips(self):
        trips = [trip(2, 500, 40, 10, "wide")] * 3 + [trip(5, 100, 12, 10, "narrow", True)] * 4
        trips += [trip(9, 100, 20, 10)] * 2
        write_seed(self.output, 1, trips)
        [seed] = ford.seeds(self.output)
        self.assertEqual(seed.then.generation, 2)
        self.assertEqual(seed.now.generation, 5)
        self.assertAlmostEqual(seed.then.directness, 0.25)
        self.assertAlmostEqual(seed.now.seconds, 10.0)
        self.assertEqual(seed.then.narrow, 0)
        self.assertTrue(seed.learned(1.5))

    def test_a_line_that_walks_as_far_as_before_has_not_learned(self):
        write_seed(self.output, 1, [trip(2, 100, 20, 10)] * 3 + [trip(8, 100, 18, 10)] * 3)
        [seed] = ford.seeds(self.output)
        self.assertFalse(seed.learned(1.5))

    def test_a_seed_with_one_generation_of_trips_or_none_compares_nothing(self):
        write_seed(self.output, 1, [trip(3, 100, 20, 10)] * 5)
        write_seed(self.output, 2, [])
        found = ford.seeds(self.output)
        self.assertFalse(any(seed.learned(1.5) for seed in found))
        self.assertIsNone(found[1].then)
        text = ford.report(found)
        self.assertIn("0 of 2 seeds", text)

    def test_directness_stays_within_one_and_a_trip_not_walked_counts_as_direct(self):
        self.assertEqual(ford.trip_of(trip(1, 10, 9, 10), TICK).directness, 1.0)
        self.assertEqual(ford.trip_of(trip(1, 10, 0, 0), TICK).directness, 1.0)

    def test_the_report_splits_trips_by_whether_the_grazer_knew_across(self):
        write_seed(self.output, 1, [trip(2, 100, 20, 10)] * 3 + [trip(6, 50, 11, 10, knew=True)] * 3)
        out = io.StringIO()
        with redirect_stdout(out):
            self.assertEqual(ford.main([str(self.output)]), 0)
        self.assertIn("did not know ACROSS: 3", out.getvalue())
        self.assertIn("knew ACROSS: 3", out.getvalue())
        self.assertIn("1 of 1 seeds", out.getvalue())

    def test_now_exactly_the_factor_times_as_direct_as_then_has_learned(self):
        write_seed(self.output, 1, [trip(2, 100, 20, 10)] * 3 + [trip(7, 100, 40, 30)] * 3)
        [seed] = ford.seeds(self.output)
        self.assertEqual(seed.then.directness, 0.5)
        self.assertEqual(seed.now.directness, 0.75)
        self.assertTrue(seed.learned(1.5))

    def test_half_of_now_through_the_narrow_ford_is_not_most_of_it(self):
        trips = [trip(2, 100, 40, 10)] * 3 + [trip(7, 100, 10, 10, "narrow")] * 2 + [trip(7, 100, 10, 10, "wide")] * 2
        write_seed(self.output, 1, trips)
        [seed] = ford.seeds(self.output)
        self.assertEqual(seed.now.narrow, 0.5)
        self.assertFalse(seed.learned(1.5))

    def test_a_generation_is_measured_by_its_median_trip_not_its_mean(self):
        trips = [trip(2, 100, 100, 10), trip(2, 300, 20, 10), trip(2, 800, 50, 30)]
        write_seed(self.output, 1, trips + [trip(6, 100, 10, 10)] * 3)
        [seed] = ford.seeds(self.output)
        self.assertAlmostEqual(seed.then.directness, 0.5)
        self.assertAlmostEqual(seed.then.seconds, 30.0)

    def test_an_empty_output_is_an_error(self):
        with redirect_stderr(io.StringIO()):
            self.assertEqual(ford.main([str(self.output)]), 2)


if __name__ == "__main__":
    unittest.main()
