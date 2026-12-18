"""Tests of main_page.py: offline, on a site made from the real head.html and Kinetra's shell.

Run: python3 -B -m unittest discover -s tools/progress/tests
"""

from __future__ import annotations

import io
import re
import sys
import tempfile
import unittest
from contextlib import redirect_stderr
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import main_page as m  # noqa: E402

HEAD = (Path(__file__).resolve().parents[2] / "release" / "web" / "head.html").read_text(encoding="utf-8")
SHELL = Path(__file__).resolve().parents[3] / "external" / "Kinetra" / "resources" / "web" / "shell.html"
COMMIT = "0123456789abcdef0123456789abcdef01234567"
BUILT = "2026-12-18T12:37:05Z"


def page(title: str = "Kinetra-Lab") -> str:
    """A page as package_web.sh writes it: a shell with head.html at the end of its head."""
    return f"<!doctype html><html><head><title>{title}</title>{HEAD}</head><body><canvas></canvas></body></html>"


def packaged(shell: str) -> str:
    """index.html as tools/release/package_web.sh makes it from a built shell."""
    shell = re.sub(r"<title>[^<]*</title>", "<title>Kinetra-Lab</title>", shell, count=1)
    return shell.replace("</head>", HEAD + "</head>", 1)


def js_literal(script: str) -> str:
    """The value of the first single-quoted JavaScript literal assigned to holder.innerHTML."""
    start = script.index("holder.innerHTML = '") + len("holder.innerHTML = '")
    out, i = [], start
    while script[i] != "'":
        if script[i] == "\\":
            nxt = script[i + 1]
            if nxt == "x":
                out.append(chr(int(script[i + 2:i + 4], 16)))
                i += 4
                continue
            out.append(nxt)
            i += 2
            continue
        out.append(script[i])
        i += 1
    return "".join(out)


class StampTest(unittest.TestCase):
    def setUp(self) -> None:
        self.dir = tempfile.TemporaryDirectory()
        self.site = Path(self.dir.name)
        (self.site / "index.html").write_text(page(), encoding="utf-8")

    def tearDown(self) -> None:
        self.dir.cleanup()

    def read(self) -> str:
        return (self.site / "index.html").read_text(encoding="utf-8")

    def test_names_its_commit_and_time(self) -> None:
        m.stamp(self.site, COMMIT, BUILT)
        stamped = self.read()
        self.assertIn("<title>Kinetra-Lab main 0123456</title>", stamped)
        self.assertIn(f"commit/{COMMIT}", stamped)
        self.assertIn("built 2026-12-18 12:37 UTC", stamped)
        # The badge's markup is a string in a script, so no </ ends the script early.
        script = stamped[stamped.rindex("<script>"):stamped.rindex("</script>")]
        self.assertNotIn("</", script)

    def test_refuses_values_that_are_not_a_sha_or_a_time(self) -> None:
        for commit, built in (("0123456", BUILT), (COMMIT.upper(), BUILT), (COMMIT + "<", BUILT),
                              (COMMIT, "2026-12-18 12:37"), (COMMIT, BUILT + "<script>")):
            with self.subTest(commit=commit, built=built), self.assertRaises(m.PageError):
                m.stamp(self.site, commit, built)

    def test_a_refusal_changes_nothing(self) -> None:
        (self.site / "index.html").write_text("<title>x</title><html>no body end</html>", encoding="utf-8")
        before = self.read()
        with redirect_stderr(io.StringIO()):
            code = m.main(["--site", str(self.site), "--commit", COMMIT, "--built", BUILT])
        self.assertEqual(code, 1)
        self.assertEqual(self.read(), before)

    def test_refuses_a_page_without_a_title(self) -> None:
        (self.site / "index.html").write_text("<body></body>", encoding="utf-8")
        with self.assertRaises(m.PageError):
            m.stamp(self.site, COMMIT, BUILT)

    def test_refuses_a_symlinked_page(self) -> None:
        target = Path(self.dir.name) / "elsewhere.html"
        target.write_text(page(), encoding="utf-8")
        (self.site / "index.html").unlink()
        (self.site / "index.html").symlink_to(target)
        with self.assertRaises(m.PageError):
            m.stamp(self.site, COMMIT, BUILT)


class ContractTest(unittest.TestCase):
    """Tests from the tester session (SMB-M87/Kinetra-Lab#1019), moved to the root when the user
    made the root show main (2026-12-18): what the issue and the README promise, on pages as the
    release's tools make them."""

    def setUp(self) -> None:
        self.dir = tempfile.TemporaryDirectory()
        self.site = Path(self.dir.name)
        (self.site / "index.html").write_text(page(), encoding="utf-8")

    def tearDown(self) -> None:
        self.dir.cleanup()

    def read(self) -> str:
        return (self.site / "index.html").read_text(encoding="utf-8")

    def test_stamps_a_page_made_from_kinetras_real_shell(self) -> None:
        # Emscripten replaces {{{ SCRIPT }}} with a <script src> tag, which adds no </body>.
        shell = SHELL.read_text(encoding="utf-8").replace(
            "{{{ SCRIPT }}}", '<script async type="text/javascript" src="kinetra.js"></script>')
        (self.site / "index.html").write_text(packaged(shell), encoding="utf-8")
        m.stamp(self.site, COMMIT, BUILT)
        self.assertIn("<title>Kinetra-Lab main 0123456</title>", self.read())
        self.assertIn('id="main-badge"', self.read())

    def test_badge_says_exactly_which_commit_and_when(self) -> None:
        m.stamp(self.site, COMMIT, BUILT)
        stamped = self.read()
        badge = js_literal(stamped[stamped.rindex("<script>"):])
        self.assertEqual(
            badge,
            '<div id="main-badge">main at '
            f'<a href="https://github.com/SMB-M87/Kinetra-Lab/commit/{COMMIT}">0123456</a>,'
            ' built 2026-12-18 12:37 UTC · <a href="https://github.com/SMB-M87/Kinetra-Lab/releases">versions</a></div>')

    def test_stamping_changes_only_the_title_and_adds_before_the_body_end(self) -> None:
        # The service worker's registration and "What is new" stay: the root keeps its worker.
        before = self.read()
        m.stamp(self.site, COMMIT, BUILT)
        after = self.read()
        head = before[:before.index("</body>")].replace(
            "<title>Kinetra-Lab</title>", "<title>Kinetra-Lab main 0123456</title>")
        self.assertTrue(after.startswith(head))
        self.assertTrue(after.endswith(before[before.index("</body>"):]))
        self.assertNotIn("<title>", after[len(head):])
        self.assertIn("navigator.serviceWorker.register('sw.js')", after)

    def test_refuses_a_commit_or_time_with_a_trailing_newline(self) -> None:
        for commit, built in ((COMMIT + "\n", BUILT), (COMMIT, BUILT + "\n")):
            with self.subTest(commit=commit, built=built), self.assertRaises(m.PageError):
                m.stamp(self.site, commit, built)

    def test_refuses_an_impossible_time_as_a_page_error(self) -> None:
        # The docstring promises PageError for a value it refuses; main() only catches that, so
        # anything else is a traceback in the Site run instead of the one-line refusal.
        for built in ("2026-02-30T12:00:00Z", "2026-12-18T25:00:00Z", "2026-13-01T00:00:00Z"):
            with self.subTest(built=built):
                before = self.read()
                stderr = io.StringIO()
                with redirect_stderr(stderr):
                    code = m.main(["--site", str(self.site), "--commit", COMMIT, "--built", built])
                self.assertEqual(code, 1)
                self.assertTrue(stderr.getvalue().startswith("main_page.py: "), stderr.getvalue())
                self.assertEqual(self.read(), before)


if __name__ == "__main__":
    unittest.main()
