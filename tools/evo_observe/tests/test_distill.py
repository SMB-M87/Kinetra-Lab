"""Tests of tools/evo_observe/distill.py on small fixed inputs, checked by hand.

Run: python3 -B -m unittest discover -s tools/evo_observe/tests -v   (CTest: kinetra_evo_observe_seeds)
"""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "evo_observe"))

import distill  # noqa: E402


class StatisticsTests(unittest.TestCase):
    def test_t_quantiles_match_the_table(self):
        # Two-sided 95% values of Student's t from any printed table.
        for df, expected in ((1, 12.706), (2, 4.303), (4, 2.776), (7, 2.365), (30, 2.042)):
            self.assertAlmostEqual(distill.t_quantile(df), expected, places=3, msg=df)
        self.assertAlmostEqual(distill.t_quantile(3, 0.99), 5.841, places=3)
        with self.assertRaises(ValueError):
            distill.t_quantile(0)

    def test_mean_and_confidence_interval(self):
        # Mean 4, standard deviation 2, half width 4.303 * 2 / sqrt(3) = 4.968.
        centre, low, high = distill.mean_ci([2.0, 4.0, 6.0])
        self.assertEqual(centre, 4.0)
        self.assertAlmostEqual(low, -0.968, places=3)
        self.assertAlmostEqual(high, 8.968, places=3)
        self.assertEqual(distill.mean_ci([5.0]), (5.0, None, None))
        self.assertEqual(distill.mean_ci([]), (None, None, None))
        self.assertEqual(distill.mean_ci([3.0, 3.0]), (3.0, 3.0, 3.0))

    def test_hedges_g(self):
        # Pooled sd sqrt((2*4 + 2*1) / 4) = 1.581; d = 2 / 1.581 = 1.265; times 1 - 3 / 15 = 0.8 gives 1.012.
        self.assertAlmostEqual(distill.hedges_g([2.0, 4.0, 6.0], [1.0, 2.0, 3.0]), 1.012, places=3)
        self.assertAlmostEqual(distill.hedges_g([1.0, 2.0, 3.0], [2.0, 4.0, 6.0]), -1.012, places=3)
        # Undefined: no spread anywhere, or too few seeds.
        self.assertIsNone(distill.hedges_g([2.0, 2.0], [1.0, 1.0]))
        self.assertIsNone(distill.hedges_g([2.0], [1.0]))
        self.assertIsNone(distill.hedges_g([], [1.0, 2.0]))


class QuantityTests(unittest.TestCase):
    def test_quantities_per_finished_seed(self):
        runs = [{"seed": 2, "status": "done"}, {"seed": 1, "status": "done"}, {"seed": 3, "status": "failed"}]
        rows = [
            {"seed": 1, "living": 10, "crafts": ["fire"], "starved": 1, "aged": 2, "caught": 0},
            {"seed": 1, "living": 0, "crafts": ["fire", "building"], "starved": 4, "aged": 0, "caught": 1},
            {"seed": 2, "living": 7, "crafts": [], "starved": 0, "aged": 3, "caught": 2},
            {"seed": 3, "living": 99, "crafts": ["fire"], "starved": 0, "aged": 0, "caught": 0},
        ]
        values = distill.seed_quantities(runs, rows)
        self.assertEqual(values["tribes_alive"], [1.0, 1.0])
        self.assertEqual(values["grazers"], [10.0, 7.0])
        self.assertEqual(values["crafts"], [2.0, 0.0])
        self.assertEqual(values["starved"], [5.0, 0.0])
        self.assertEqual(values["aged"], [2.0, 3.0])
        self.assertEqual(values["caught"], [1.0, 2.0])
        # Without flows.jsonl, a run of pieces, there are no efficiencies.
        self.assertEqual(values["efficiency_grazers"], [])
        flows = [{"seed": 1, "efficiency_grazers": 0.01, "efficiency_hunters": None},
                 {"seed": 2, "efficiency_grazers": 0.02, "efficiency_hunters": 0.1},
                 {"seed": 3, "efficiency_grazers": 0.5, "efficiency_hunters": 0.5}]
        values = distill.seed_quantities(runs, rows, flows)
        self.assertEqual(values["efficiency_grazers"], [0.01, 0.02])
        self.assertEqual(values["efficiency_hunters"], [0.1])


class SweepTests(unittest.TestCase):
    def test_settings_are_ranked_by_absolute_effect(self):
        base = [10.0, 12.0, 14.0]
        findings = [
            distill.Finding("sweep", "grazers", [11.0, 13.0, 15.0], "base", base, "--a 1"),   # g = 0.4
            distill.Finding("sweep", "grazers", [2.0, 4.0, 6.0], "base", base, "--b 1"),      # g = -3.2
            distill.Finding("sweep", "grazers", [16.0, 18.0, 20.0], "base", base, "--c 1"),   # g = 2.4
            distill.Finding("sweep", "grazers", [10.0, 12.0, 14.0], "base", base, "--d 1"),   # g = 0
            distill.Finding("sweep", "crafts", [9.0, 9.0, 9.0], "base", [1.0, 1.0, 1.0], "--a 1"),
        ]
        ranked = distill.rank_sweep(findings, "grazers")
        self.assertEqual([finding.setting for finding in ranked], ["--b 1", "--c 1", "--a 1", "--d 1"])
        self.assertEqual([finding.rank for finding in ranked], [1, 2, 3, 4])
        self.assertAlmostEqual(ranked[0].row()["hedges_g"], -3.2, places=6)
        self.assertIsNone(findings[4].rank)

    def test_apart_without_spread_ranks_first(self):
        base = [5.0, 5.0]
        findings = [distill.Finding("s", "crafts", [6.0, 7.0], "base", base, "--x"),
                    distill.Finding("s", "crafts", [7.0, 7.0], "base", base, "--y"),
                    distill.Finding("s", "crafts", [5.0, 5.0], "base", base, "--z")]
        self.assertEqual([finding.setting for finding in distill.rank_sweep(findings, "crafts")],
                         ["--y", "--x", "--z"])

    def test_findings_are_written_as_table_and_lines(self):
        base = [10.0, 12.0, 14.0]
        findings = [distill.Finding("sweep", "grazers", base, setting="base"),
                    distill.Finding("sweep", "grazers", [2.0, 4.0, 6.0], "base", base, "--b 1")]
        distill.rank_sweep(findings[1:], "grazers")
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)
            distill.write_findings(output, findings, {"sweep": "grazers"})
            lines = [json.loads(line) for line in (output / "findings.jsonl").read_text().splitlines()]
            table = (output / "findings.md").read_text()
        self.assertEqual(lines[0]["control"], None)
        self.assertEqual((lines[1]["setting"], lines[1]["rank"], lines[1]["difference"]), ("--b 1", 1, -8.0))
        self.assertIn("| `grazers` | 3 | 4.0 [-1.0, 9.0] | 12.0 [7.0, 17.0] | -8.0 | -3.20 |", table)
        self.assertIn("| 1 | `--b 1` | 4.0 | 12.0 | -3.20 |", table)


if __name__ == "__main__":
    unittest.main()
