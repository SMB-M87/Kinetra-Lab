"""Tests of tools/math_check/check_math.py, and the check itself on this tree.

Run: python3 -B -m unittest discover -s tools/math_check/tests -v   (CTest: kinetra_math_check)
"""

from __future__ import annotations

import contextlib
import io
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
# No __pycache__ next to the tool, where it would show up as an untracked changed path.
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "math_check"))

import check_math as cm  # noqa: E402


def rules(line: str) -> list[str]:
    return [hit.rule for hit in cm.scan_text("labs/x/src/a.cpp", line + "\n")]


def run(root: Path, *arguments: str) -> tuple[int, str]:
    out = io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
        status = cm.main(["--root", str(root), *arguments])
    return status, out.getvalue()


class RuleTests(unittest.TestCase):
    def test_each_rule_finds_its_pattern(self):
        cases = {
            "float c = std::cos(angle);": ["trig"],
            "auto a = atan2f(v.y, v.x);": ["trig"],
            "float d = std::sqrt(x);": ["root"],
            "if (sqrt(pow(a.x - b.x, 2) + pow(a.y - b.y, 2)) < r) {": ["root"],
            "angle = std::remainder(angle, turn);": ["wrap"],
            "float rest = std::fmod(distance, total);": ["wrap"],
            "const float turn = 6.283185307f;": ["pi"],
            "float half = std::numbers::pi_v<float> / 2;": ["pi"],
            "float d = a.x * b.x + a.y * b.y;": ["product"],
            "float l = delta.x * delta.x + delta.y * delta.y;": ["product"],
            "float c = a.x * b.y - a.y * b.x;": ["product"],
            "auto p = s.start + (s.end - s.start) * t;": ["interpolation"],
            "auto p = a * (1 - t) + b * t;": ["interpolation"],
            "auto m = std::lerp(a, b, t);": ["interpolation"],
            "std::uniform_int_distribution<int> pick(0, 3);": ["random"],
            "std::shuffle(v.begin(), v.end(), random);": ["random"],
            "int c = int(random() % columns);": ["random"],
            "auto product = std::uint64_t{random()} * range;": ["random"],
            "int v = rand();": ["random"],
            "int row = int(std::floor(p.y / cell));": ["raster"],
            "auto n = std::lround(offset.x / size);": ["raster"],
        }
        for line, expected in cases.items():
            with self.subTest(line=line):
                self.assertEqual(rules(line), expected)

    def test_kinetra_calls_and_plain_arithmetic_pass(self):
        for line in (
            "auto d = kinetra::unit_vector(heading);",
            "float s = kinetra::sin(t) + kinetra::sqrt(t);",
            "float l = kinetra::length(a - b);",
            "auto r = kinetra::uniform_unit(simulation.wander_random()) * 2;",
            "std::mt19937 random(seed);",
            "const auto chosen = seed ? *seed : std::random_device{}();",
            "float w = area.max.x - area.min.x;",
            "float f = gain * (1 - friction_) / friction_;",
            "auto next = (index + 1) % stops.size();",
            "auto c = object.floor(level);",
            "float t = std::clamp(std::abs(v), 0.f, 1.f);",
            "auto e = tile.x * scale.x + offset.y * scale.y;",
        ):
            with self.subTest(line=line):
                self.assertEqual(rules(line), [])

    def test_comments_and_literals_are_not_code(self):
        text = (
            "// std::sqrt(x) in a comment\n"
            "/* std::fmod(a, b)\n   std::floor(c) */ int a = 0;\n"
            'const char *s = "std::cos(x) // not a comment"; float c = std::cos(x);\n'
            "auto big = 1'000'000; char q = '\"'; float r = std::sqrt(y);\n"
            'auto raw = R"x(std::sin(1) " )x"; float t = std::tan(z);\n'
        )
        hits = cm.scan_text("labs/x/src/a.cpp", text)
        self.assertEqual([(h.line, h.rule) for h in hits], [(4, "trig"), (5, "root"), (6, "trig")])
        self.assertEqual(text.count("\n"), cm.strip_code(text).count("\n"))

    def test_a_line_counts_once_per_rule(self):
        self.assertEqual(rules("return {std::fmod(a.x, s), std::fmod(a.y, s)};"), ["wrap"])
        self.assertEqual(rules("float d = std::sqrt(x) * std::cos(y);"), ["trig", "root"])


class AllowlistTests(unittest.TestCase):
    def test_parses_both_kinds(self):
        entries, errors = cm.parse_allowlist(
            "# comment\n\ncurrent labs/a/src/a.cpp trig 2\n"
            "exception labs/a/src/b.cpp raster 1 rounds a number for the HUD  # note\n")
        self.assertEqual(errors, [])
        self.assertEqual([(e.kind, e.path, e.rule, e.count, e.reason) for e in entries],
                         [("current", "labs/a/src/a.cpp", "trig", 2, ""),
                          ("exception", "labs/a/src/b.cpp", "raster", 1, "rounds a number for the HUD")])

    def test_reports_each_malformed_line(self):
        cases = {
            "current labs/a.cpp trig": "expected",
            "allowed labs/a.cpp trig 1": "unknown kind",
            "current labs/a.cpp sums 1": "unknown rule",
            "current labs/a.cpp trig 0": "not a positive number",
            "exception labs/a.cpp trig 1": "needs its reason",
            "current labs/a.cpp trig 1 because": "takes no reason",
            "current labs/a.cpp trig 1\ncurrent labs/a.cpp trig 2": "second line",
        }
        for text, expected in cases.items():
            with self.subTest(text=text):
                errors = cm.parse_allowlist(text)[1]
                self.assertEqual(len(errors), 1)
                self.assertIn(expected, errors[0])


class CheckTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.root = Path(self.directory.name)
        self.addCleanup(self.directory.cleanup)

    def write(self, path: str, text: str) -> None:
        target = self.root / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8")

    def allow(self, text: str) -> None:
        self.write(str(cm.ALLOWLIST), text)

    def git(self, *arguments: str) -> str:
        return subprocess.run(
            ["git", "-C", str(self.root), "-c", "user.name=t", "-c", "user.email=t@example.invalid",
             "-c", "commit.gpgsign=false", *arguments],
            check=True, capture_output=True, text=True).stdout.strip()

    def test_clean_tree_passes(self):
        self.write("labs/a/src/a.cpp", "float f(float x) { return kinetra::sin(x); }\n")
        status, out = run(self.root)
        self.assertEqual(status, 0, out)

    def test_new_mathematics_fails_with_its_line(self):
        self.write("labs/a/src/a.cpp", "int a;\nfloat f(float x) { return std::sin(x); }\n")
        status, out = run(self.root)
        self.assertEqual(status, 1)
        self.assertIn("labs/a/src/a.cpp:2: float f(float x)", out)
        self.assertIn("the allowlist has 0", out)

    def test_allowlisted_count_passes_and_one_more_fails(self):
        self.write("labs/a/include/a/a.h", "inline float f(float x) { return std::sin(x); }\n")
        self.allow("current labs/a/include/a/a.h trig 1\n")
        self.assertEqual(run(self.root)[0], 0)
        self.write("labs/a/include/a/a.h",
                   "inline float f(float x) { return std::sin(x); }\ninline float g(float x) { return std::cos(x); }\n")
        status, out = run(self.root)
        self.assertEqual(status, 1)
        self.assertIn("2 `trig` line(s), the allowlist has 1", out)

    def test_stale_count_fails(self):
        self.write("labs/a/src/a.cpp", "float f(float x) { return std::sin(x); }\n")
        self.allow("current labs/a/src/a.cpp trig 2\ncurrent labs/a/src/gone.cpp root 1\n")
        status, out = run(self.root)
        self.assertEqual(status, 1)
        self.assertIn("lower its count to 1", out)
        self.assertIn("remove the line", out)

    def test_exception_counts_like_current(self):
        self.write("labs/a/src/a.cpp", "float f(float x) { return std::floor(x); }\n")
        self.allow("exception labs/a/src/a.cpp raster 1 rounds a label\n")
        self.assertEqual(run(self.root)[0], 0)

    def test_malformed_allowlist_fails(self):
        self.write("labs/a/src/a.cpp", "int a;\n")
        self.allow("exception labs/a/src/a.cpp raster 1\n")
        status, out = run(self.root)
        self.assertEqual(status, 1)
        self.assertIn("needs its reason", out)

    def test_only_lab_sources_are_read(self):
        for path in ("labs/a/tests/a_tests.cpp", "tools/capture/src/a.cpp", "launcher/src/a.cpp",
                     "labs/a/src/notes.txt"):
            self.write(path, "float f(float x) { return std::sin(x); }\n")
        self.assertEqual(run(self.root)[0], 0)

    def test_base_lets_a_case_move_but_not_appear(self):
        self.git("init", "-q")
        self.write("labs/a/src/a.cpp", "float f(float x) { return std::sin(x); }\n")
        self.allow("current labs/a/src/a.cpp trig 1\n")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "base")
        base = self.git("rev-parse", "HEAD")

        (self.root / "labs/a/src/a.cpp").rename(self.root / "labs/a/src/b.cpp")
        self.allow("current labs/a/src/b.cpp trig 1\n")
        self.assertEqual(run(self.root, "--base", base)[0], 0)

        self.write("labs/a/src/c.cpp", "float g(float x) { return std::cos(x); }\n")
        self.allow("current labs/a/src/b.cpp trig 1\ncurrent labs/a/src/c.cpp trig 1\n")
        status, out = run(self.root, "--base", base)
        self.assertEqual(status, 1)
        self.assertIn("count 2, and 1 at", out)

        self.allow("current labs/a/src/b.cpp trig 1\nexception labs/a/src/c.cpp trig 1 a color wave\n")
        self.assertEqual(run(self.root, "--base", base)[0], 0)

    def test_base_without_allowlist_is_not_compared(self):
        self.git("init", "-q")
        self.write("labs/a/src/a.cpp", "int a;\n")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "base")
        self.write("labs/a/src/a.cpp", "float f(float x) { return std::sin(x); }\n")
        self.allow("current labs/a/src/a.cpp trig 1\n")
        status, out = run(self.root, "--base", "HEAD")
        self.assertEqual(status, 0, out)
        self.assertIn("no allowlist at HEAD", out)

    def test_unknown_base_is_a_usage_error(self):
        self.git("init", "-q")
        self.write("labs/a/src/a.cpp", "int a;\n")
        self.assertEqual(run(self.root, "--base", "no-such-ref")[0], 2)


class TreeTests(unittest.TestCase):
    def test_this_tree_matches_its_allowlist(self):
        status, out = run(ROOT)
        self.assertEqual(status, 0, out)

    def test_every_rule_has_a_hint(self):
        for rule in cm.RULES:
            self.assertTrue(rule.hint, rule.name)


if __name__ == "__main__":
    unittest.main()
