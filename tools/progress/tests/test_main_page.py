"""Tests of main_page.py: offline, on a site made from the real head.html.

Run: python3 -B -m unittest discover -s tools/progress/tests
"""

from __future__ import annotations

import io
import sys
import tempfile
import unittest
from contextlib import redirect_stderr
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import main_page as m  # noqa: E402

HEAD = (Path(__file__).resolve().parents[2] / "release" / "web" / "head.html").read_text(encoding="utf-8")
COMMIT = "0123456789abcdef0123456789abcdef01234567"
BUILT = "2026-12-18T12:37:05Z"


def page(title: str = "Kinetra-Lab") -> str:
    """A page as package_web.sh writes it: Kinetra's shell with head.html at the end of its head."""
    return f"<!doctype html><html><head><title>{title}</title>{HEAD}</head><body><canvas></canvas></body></html>"


def site(root: Path) -> Path:
    (root / "main").mkdir(parents=True)
    (root / "index.html").write_text(page(), encoding="utf-8")
    (root / "main" / "index.html").write_text(page(), encoding="utf-8")
    (root / "main" / "sw.js").write_text("// worker", encoding="utf-8")
    return root


class StampTest(unittest.TestCase):
    def setUp(self) -> None:
        self.dir = tempfile.TemporaryDirectory()
        self.site = site(Path(self.dir.name))

    def tearDown(self) -> None:
        self.dir.cleanup()

    def test_head_has_the_registration_the_script_removes(self) -> None:
        # Guards the coupling with tools/release/web/head.html.
        self.assertEqual(HEAD.count(m.WORKER), 1)

    def test_main_page_names_its_commit_and_time_and_has_no_worker(self) -> None:
        m.stamp(self.site, COMMIT, BUILT)
        stamped = (self.site / "main" / "index.html").read_text(encoding="utf-8")
        self.assertIn("<title>Kinetra-Lab main 0123456</title>", stamped)
        self.assertIn(f"commit/{COMMIT}", stamped)
        self.assertIn("built 2026-12-18 12:37 UTC", stamped)
        self.assertNotIn(m.WORKER, stamped)
        self.assertFalse((self.site / "main" / "sw.js").exists())
        # The badge's markup is a string in a script, so no </ ends the script early.
        script = stamped[stamped.rindex("<script>"):stamped.rindex("</script>")]
        self.assertNotIn("</", script)

    def test_root_links_main_once(self) -> None:
        m.stamp(self.site, COMMIT, BUILT)
        root = (self.site / "index.html").read_text(encoding="utf-8")
        self.assertIn('href="main/"', root)
        self.assertIn(m.WORKER, root)  # the newest version keeps its worker
        self.assertEqual(m.link_root(root), root)

    def test_refuses_values_that_are_not_a_sha_or_a_time(self) -> None:
        for commit, built in (("0123456", BUILT), (COMMIT.upper(), BUILT), (COMMIT + "<", BUILT),
                              (COMMIT, "2026-12-18 12:37"), (COMMIT, BUILT + "<script>")):
            with self.subTest(commit=commit, built=built), self.assertRaises(m.PageError):
                m.stamp(self.site, commit, built)

    def test_a_refusal_changes_nothing(self) -> None:
        (self.site / "index.html").write_text("<html>no body end</html>", encoding="utf-8")
        before = (self.site / "main" / "index.html").read_text(encoding="utf-8")
        with redirect_stderr(io.StringIO()):
            code = m.main(["--site", str(self.site), "--commit", COMMIT, "--built", BUILT])
        self.assertEqual(code, 1)
        self.assertEqual((self.site / "main" / "index.html").read_text(encoding="utf-8"), before)
        self.assertTrue((self.site / "main" / "sw.js").exists())

    def test_refuses_a_page_without_the_registration(self) -> None:
        (self.site / "main" / "index.html").write_text("<title>x</title><body></body>", encoding="utf-8")
        with self.assertRaises(m.PageError):
            m.stamp(self.site, COMMIT, BUILT)

    def test_refuses_a_symlinked_page(self) -> None:
        target = Path(self.dir.name) / "elsewhere.html"
        target.write_text(page(), encoding="utf-8")
        (self.site / "main" / "index.html").unlink()
        (self.site / "main" / "index.html").symlink_to(target)
        with self.assertRaises(m.PageError):
            m.stamp(self.site, COMMIT, BUILT)


if __name__ == "__main__":
    unittest.main()
