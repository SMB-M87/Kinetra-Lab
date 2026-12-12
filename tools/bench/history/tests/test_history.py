"""Unit tests of the experiment history: record_point.py, append_point.py and build_page.py."""

from __future__ import annotations

import copy
import datetime as dt
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import append_point as a  # noqa: E402
import build_page as p  # noqa: E402
import record_point as r  # noqa: E402

ENV = dict(os.environ, GIT_AUTHOR_NAME="t", GIT_AUTHOR_EMAIL="t@example.com",
           GIT_COMMITTER_NAME="t", GIT_COMMITTER_EMAIL="t@example.com")


def git(repo: Path, *args: str, when: str = "2026-12-01T10:00:00Z") -> str:
    env = dict(ENV, GIT_AUTHOR_DATE=when, GIT_COMMITTER_DATE=when)
    return subprocess.run(["git", "-C", str(repo), *args], check=True, capture_output=True,
                          text=True, env=env).stdout.strip()


def commit(repo: Path, subject: str, when: str) -> str:
    git(repo, "commit", "--allow-empty", "-q", "-m", subject, when=when)
    return git(repo, "rev-parse", "HEAD")


def output(directory: Path, lab: str, sha: str, header: str, rows: list[str],
           fingerprint: str = "00112233aabbccdd", compiler: str = "GCC 13.3.0") -> Path:
    """A kinetra_bench output: run.json and runs.csv."""
    directory.mkdir(parents=True)
    (directory / "runs.csv").write_text(header + "\n" + "\n".join(rows) + "\n", encoding="utf-8")
    run = {"experiment": {"file": f"labs/{lab}/experiments/standard.json", "fingerprint": fingerprint,
                          "text": json.dumps({"lab": lab})},
           "labCommit": sha, "kinetraCommit": "b" * 40, "buildType": "Release",
           "compiler": compiler, "jobs": 4, "wallSeconds": 12.5}
    (directory / "run.json").write_text(json.dumps(run), encoding="utf-8")
    return directory


I4SIM = "mode,blueprint,seed,completed,products_per_hour,first_violation_tick,elapsed_ms,ticks_per_second,replay"
DEMO = "variant,scenario,seed,legs_per_min,contact_pair_s,fingerprint,elapsed_ms,ticks_per_second,replay"


class Repo(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.repo = self.root / "lab"
        self.repo.mkdir()
        git(self.repo, "init", "-q", "-b", "main")
        self.first = commit(self.repo, "Initial", "2026-12-01T10:00:00Z")

    def tearDown(self):
        self.temp.cleanup()

    def i4sim(self, name: str, sha: str, products: tuple[str, str] = ("100", "200"),
              elapsed: str = "50", **kwargs) -> Path:
        rows = [f"improved,floor-a,1,10,{products[0]},,{elapsed},1000,kinetra_bench run x",
                f"improved,floor-a,2,12,{products[1]},,{elapsed},1000,kinetra_bench run x",
                "rvo,floor-a,1,4,50,,70,900,kinetra_bench run x"]
        return output(self.root / name, "i4sim", sha, I4SIM, rows, **kwargs)

    def demo(self, name: str, sha: str) -> Path:
        rows = ["reciprocal,maze,1,20,0.5,abc,3,10,x", "reciprocal,maze,2,22,0.25,abd,3,10,x",
                "reciprocal,chaos,1,30,1.0,abe,3,10,x"]
        return output(self.root / name, "demo", sha, DEMO, rows)


class RecordPoint(Repo):
    def test_means_per_variant_and_scenario_in_both_layouts(self):
        made = r.point([self.i4sim("i", self.first), self.demo("d", self.first)], self.repo, 7)
        self.assertEqual(made["commit"], self.first)
        self.assertEqual(made["date"], "2026-12-01T10:00:00Z")
        self.assertEqual(made["run"], 7)
        self.assertEqual([e["lab"] for e in made["experiments"]], ["demo", "i4sim"])
        i4sim = made["experiments"][1]
        cell = i4sim["variants"]["improved"]["scenarios"]["floor-a"]
        self.assertEqual(cell["runs"], 2)
        self.assertEqual(cell["means"], {"completed": 11.0, "products_per_hour": 150.0})
        demo = made["experiments"][0]["variants"]["reciprocal"]["scenarios"]
        self.assertEqual(demo["maze"]["means"], {"legs_per_min": 21.0, "contact_pair_s": 0.375})
        self.assertEqual(demo["chaos"]["runs"], 1)
        self.assertEqual(i4sim["wall_s"], 12.5)

    def test_the_digest_ignores_timings_and_sees_every_result(self):
        base = r.point([self.i4sim("a", self.first)], self.repo, None)
        slower = r.point([self.i4sim("b", self.first, elapsed="99")], self.repo, None)
        other = r.point([self.i4sim("c", self.first, products=("100", "201"))], self.repo, None)

        def digest(point):
            return point["experiments"][0]["variants"]["improved"]["digest"]
        self.assertEqual(digest(base), digest(slower))
        self.assertNotEqual(digest(base), digest(other))
        self.assertEqual(base["experiments"][0]["variants"]["rvo"]["digest"],
                         other["experiments"][0]["variants"]["rvo"]["digest"])

    def test_only_a_release_build_unless_asked(self):
        out = self.i4sim("a", self.first)
        run = json.loads((out / "run.json").read_text(encoding="utf-8"))
        run["buildType"] = "Debug"
        (out / "run.json").write_text(json.dumps(run), encoding="utf-8")
        with self.assertRaises(r.PointError):
            r.point([out], self.repo, None)
        self.assertEqual(r.point([out], self.repo, None, any_build=True)["commit"], self.first)
        run["buildType"] = "Release"
        run["labCommit"] = self.first + "-dirty"
        (out / "run.json").write_text(json.dumps(run), encoding="utf-8")
        with self.assertRaises(r.PointError):
            r.point([out], self.repo, None)
        self.assertEqual(r.point([out], self.repo, None, any_build=True)["commit"], self.first)

    def test_outputs_of_different_commits_are_refused(self):
        second = commit(self.repo, "Second", "2026-12-02T10:00:00Z")
        with self.assertRaises(r.PointError):
            r.point([self.i4sim("a", self.first), self.demo("d", second)], self.repo, None)

    def test_writes_a_point_that_append_point_accepts(self):
        out = self.root / "point.json"
        self.assertEqual(r.main(["--out", str(out), "--root", str(self.repo), "--run", "3",
                                 str(self.i4sim("a", self.first))]), 0)
        self.assertTrue(a.append(out, self.first, self.root / "data"))


class AppendPoint(Repo):
    def setUp(self):
        super().setUp()
        self.point = r.point([self.i4sim("a", self.first)], self.repo, 1)
        self.data = self.root / "data"

    def write(self, point: object, name: str = "point.json") -> Path:
        path = self.root / name
        path.write_text(json.dumps(point), encoding="utf-8")
        return path

    def refused(self, point: object) -> None:
        with self.assertRaises(a.Refused):
            a.append(self.write(point), self.first, self.data)
        self.assertFalse((self.data / a.RESULTS).exists())

    def test_the_first_point_makes_the_file_and_a_second_of_the_commit_is_skipped(self):
        path = self.write(self.point)
        self.assertTrue(a.append(path, self.first, self.data))
        self.assertTrue(a.append(path, self.first, self.data) is False)
        lines = (self.data / a.RESULTS).read_text(encoding="utf-8").splitlines()
        self.assertEqual(len(lines), 1)
        self.assertEqual(json.loads(lines[0]), self.point)
        self.assertTrue((self.data / "README.md").exists())

    def test_another_commit_than_the_run_is_refused(self):
        with self.assertRaises(a.Refused):
            a.append(self.write(self.point), "c" * 40, self.data)

    def test_broken_points_are_refused(self):
        def changed(edit):
            point = copy.deepcopy(self.point)
            edit(point)
            return point
        self.refused(changed(lambda q: q.update(format=2)))
        self.refused(changed(lambda q: q.update(extra=1)))
        self.refused(changed(lambda q: q.update(date="yesterday")))
        self.refused(changed(lambda q: q["experiments"][0].update(file="../../etc/passwd")))
        self.refused(changed(lambda q: q["experiments"][0]["variants"].update({"<b>": {}})))
        self.refused(changed(lambda q: q["experiments"][0]["variants"]["improved"]["scenarios"]
                             ["floor-a"]["means"].update(products_per_hour=True)))
        self.refused(changed(lambda q: q["experiments"].append(q["experiments"][0])))
        self.refused([1, 2])

    def test_not_finite_and_oversized_points_are_refused(self):
        path = self.root / "nan.json"
        text = json.dumps(self.point).replace('"products_per_hour":', '"products_per_hour": NaN, "x":', 1)
        path.write_text(text, encoding="utf-8")
        with self.assertRaises(a.Refused):
            a.append(path, self.first, self.data)
        big = self.root / "big.json"
        big.write_text(" " * (a.MAX_BYTES + 1) + json.dumps(self.point), encoding="utf-8")
        with self.assertRaises(a.Refused):
            a.append(big, self.first, self.data)
        self.assertFalse((self.data / a.RESULTS).exists())

    def test_the_line_is_written_anew_from_the_checked_point(self):
        path = self.write(self.point)
        path.write_text("\n\n" + path.read_text(encoding="utf-8") + "\n", encoding="utf-8")
        self.assertEqual(a.main(["--point", str(path), "--commit", self.first,
                                 "--data", str(self.data)]), 0)
        line = (self.data / a.RESULTS).read_text(encoding="utf-8")
        self.assertEqual(line, json.dumps(self.point, sort_keys=True, separators=(",", ":")) + "\n")


CHARTS = {"experiments": [
    {"file": "labs/i4sim/experiments/standard.json", "charts": [
        {"column": "products_per_hour", "label": "Products per hour", "better": "higher"},
        {"column": "completed", "label": "Completed"}]},
    {"file": "labs/demo/experiments/standard.json", "charts": [
        {"column": "legs_per_min", "label": "Legs per minute", "better": "higher"}]}]}


class BuildPage(Repo):
    def history(self, specs: list[tuple[str, dict]]) -> Path:
        """Appends one point per (commit, i4sim keyword arguments)."""
        data = self.root / "data"
        for index, (sha, kwargs) in enumerate(specs):
            point = r.point([self.i4sim(f"o{index}", sha, **kwargs)], self.repo, index + 1)
            path = self.root / f"p{index}.json"
            path.write_text(json.dumps(point), encoding="utf-8")
            a.append(path, sha, data)
        return data / a.RESULTS

    def build(self, data: Path) -> str:
        charts = self.root / "charts.json"
        charts.write_text(json.dumps(CHARTS), encoding="utf-8")
        now = dt.datetime(2026, 12, 11, 12, 0, tzinfo=dt.timezone.utc)
        return p.build(data, charts, self.root / "site" / "bench", self.repo, now).read_text(encoding="utf-8")

    def test_an_empty_history(self):
        text = self.build(self.root / "missing.jsonl")
        self.assertIn("No results yet", text)
        self.assertNotIn("<script", text)

    def test_charts_and_a_change_named_by_its_range_of_commits(self):
        b = commit(self.repo, "Merge pull request #11 from x/one", "2026-12-02T10:00:00Z")
        commit(self.repo, "Merge pull request #12 from x/two", "2026-12-03T10:00:00Z")
        d = commit(self.repo, "Merge pull request #13 from x/three", "2026-12-04T10:00:00Z")
        data = self.history([(self.first, {}), (b, {}), (d, {"products": ("90", "200")})])
        text = self.build(data)
        self.assertIn("i4sim", text)
        self.assertIn("3 measured commits", text)
        self.assertIn("Products per hour ↑", text)
        self.assertEqual(text.count('<svg class="spark"'), 4)
        self.assertIn("Where the results changed (1)", text)
        self.assertIn(f"compare/{b}...{d}", text)
        self.assertIn("/pull/12\">#12</a>, <a href=\"https://github.com/SMB-M87/Kinetra-Lab/pull/13\">#13</a>", text)
        self.assertNotIn("/pull/11\"", text)
        self.assertIn("improved: Products per hour 150 → 145 (-3.3 %) worse.", text)
        self.assertIn("No results yet", text)  # Demo's section
        self.assertNotIn("<script", text)

    def test_a_new_experiment_text_breaks_the_line(self):
        b = commit(self.repo, "Merge pull request #11 from x/one", "2026-12-02T10:00:00Z")
        c = commit(self.repo, "Merge pull request #12 from x/two", "2026-12-03T10:00:00Z")
        data = self.history([(self.first, {}), (b, {}), (c, {"fingerprint": "ffffffff00000000"})])
        text = self.build(data)
        self.assertIn("The experiment&#x27;s file changed: a new line starts.", text)
        # Two samples joined, the third alone: one polyline per sparkline, not one through all three.
        improved = text.split('<td class="variant">improved</td>')[1].split("</td>")[0]
        self.assertEqual(improved.count("<polyline"), 1)
        self.assertEqual(improved.count('points="'), 1)
        self.assertEqual(improved.split('points="')[1].split('"')[0].count(","), 2)

    def test_points_are_drawn_in_commit_order_and_escaped(self):
        b = commit(self.repo, "Merge pull request #11 from x/one", "2026-12-02T10:00:00Z")
        data = self.history([(b, {}), (self.first, {})])
        lines = data.read_text(encoding="utf-8").splitlines()
        self.assertEqual(json.loads(lines[0])["commit"], b)
        series = p.samples(p.load(data), "labs/i4sim/experiments/standard.json")
        self.assertEqual([s.commit for s in series], [self.first, b])
        broken = self.root / "broken.jsonl"
        broken.write_text(lines[0] + "\nnot json\n", encoding="utf-8")
        self.assertEqual(len(p.load(broken)), 1)

    def test_numbers(self):
        self.assertEqual(p.number(30330.4), "30,330")
        self.assertEqual(p.number(0.123456), "0.1235")
        self.assertEqual(p.relative(0, 5), "")


if __name__ == "__main__":
    unittest.main()
