"""Tests of build_page.py: offline, on temporary git repositories and fixture pull requests.

Run: python3 -B -m unittest discover -s tools/progress/tests
"""

from __future__ import annotations

import datetime as dt
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import build_page as b  # noqa: E402

GIF = b"GIF89a\x01\x00\x01\x00\x00\x00\x00;"


def run(repo: Path, *args: str, when: int = 0) -> str:
    stamp = f"2026-12-{1 + when:02d}T12:00:00+00:00"
    env = dict(os.environ, GIT_AUTHOR_DATE=stamp, GIT_COMMITTER_DATE=stamp,
               GIT_AUTHOR_NAME="t", GIT_AUTHOR_EMAIL="t@example.com",
               GIT_COMMITTER_NAME="t", GIT_COMMITTER_EMAIL="t@example.com",
               GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1")
    return subprocess.run(["git", "-C", str(repo), *args], check=True, capture_output=True,
                          text=True, env=env).stdout


def init(repo: Path) -> None:
    repo.mkdir(parents=True)
    run(repo, "init", "-q", "-b", "main")
    run(repo, "commit", "-q", "--allow-empty", "-m", "start")


def merge(repo: Path, number: int, when: int, files: dict[str, bytes] | None = None,
          branch: str = "feat/x") -> None:
    """A merge commit as GitHub makes it, with `files` changed on the merged branch."""
    run(repo, "switch", "-q", "-c", f"pr{number}")
    for name, data in (files or {f"file{number}.txt": b"x"}).items():
        path = repo / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        run(repo, "add", name)
    run(repo, "commit", "-q", "-m", f"change {number}", when=when)
    run(repo, "switch", "-q", "main")
    run(repo, "merge", "-q", "--no-ff", "-m", f"Merge pull request #{number} from SMB-M87/{branch}",
        f"pr{number}", when=when)


def pull(repo: str, number: int) -> dict:
    return {"title": f"{repo.split('/')[1]} change {number}",
            "body": f"## What and why\n\nCloses #{number}\n\nChange {number} does one thing. It helps.",
            "html_url": f"https://github.com/{repo}/pull/{number}",
            "merged_at": None}


class Summary(unittest.TestCase):
    def test_takes_what_and_why_without_markdown_or_closing_line(self):
        body = ("## Problem\n\nNot this.\n\n## What and why\n\nCloses #5\n\n"
                "The **page** shows [merges](https://x.y) and `clips`. It refreshes on a push. "
                "It needs no script. A fourth sentence stays out.\n\n## Verification\n\nNo.")
        self.assertEqual(b.summary(body), "The page shows merges and clips. It refreshes on a "
                         "push. It needs no script.")

    def test_falls_back_to_summary_then_first_paragraphs(self):
        self.assertEqual(b.summary("## Summary\n\nOld template text.\n\n## Changes\n\n- a"),
                         "Old template text.")
        self.assertEqual(b.summary("<!-- comment -->\nJust a line.\n\n| a | b |\n"), "Just a line.")

    def test_never_fails_on_an_empty_or_template_body(self):
        self.assertEqual(b.summary(None), "")
        self.assertEqual(b.summary("## What and why\n\nCloses #\n\n## Verification\n"), "")

    def test_cuts_a_long_text(self):
        text = b.summary("## What and why\n\n" + "word " * 200)
        self.assertLessEqual(len(text), b.SUMMARY_CHARACTERS + 2)
        self.assertTrue(text.endswith("…"))

    def test_lists_and_code_blocks(self):
        body = "## What and why\n\n- First point.\n- Second point.\n\n```\ncode();\n```\n"
        self.assertEqual(b.summary(body), "First point. Second point.")


    def test_part_of_with_prose_keeps_the_prose(self):
        # The shape of this repository's own descriptions, such as pull request 874's.
        body = ("## What and why\n\nPart of #503: the issue's first step. A new workflow, `site.yml`, "
                "publishes the page.\n\n**What the user does after the merge, once:**\n\n1. Settings.\n")
        self.assertEqual(b.summary(body), "The issue's first step. A new workflow, site.yml, "
                         "publishes the page. What the user does after the merge, once: Settings.")
        self.assertEqual(b.summary("## What and why\n\nCloses #5, SMB-M87/Kinetra#7.\n\nThe text."),
                         "The text.")
        self.assertEqual(b.summary("## What and why\n\nCloses the gap in the page."),
                         "Closes the gap in the page.")

    def test_identifiers_keep_their_underscores(self):
        body = ("## What and why\n\nAdds `kinetra_evo_observe_seeds` and run_once_at, "
                "with _emphasis_ and __strong__ words.")
        self.assertEqual(b.summary(body), "Adds kinetra_evo_observe_seeds and run_once_at, "
                         "with emphasis and strong words.")

    def test_a_real_description(self):
        # Pull request 872's What and why, as merged.
        body = ("## What and why\n\nCloses #528\n\n`tidy_changed.py --sarif FILE` also writes the "
                "findings as SARIF, and CI's `clang-tidy` entry uploads it with "
                "`github/codeql-action/upload-sarif@v4` under category `clang-tidy`. The failed step "
                "stays the gate.\n\n## Release video\n")
        self.assertEqual(b.summary(body), "tidy_changed.py --sarif FILE also writes the findings "
                         "as SARIF, and CI's clang-tidy entry uploads it with "
                         "github/codeql-action/upload-sarif@v4 under category clang-tidy. The failed "
                         "step stays the gate.")


class Times(unittest.TestCase):
    def test_merges_sort_by_the_moment_not_the_text(self):
        later = b.Merge(b.LAB_REPO, 1, "2026-12-11T21:30:00+00:00")
        earlier = b.Merge(b.KINETRA_REPO, 2, "2026-12-11T22:00:00+01:00")
        self.assertGreater(b.instant(later.merged_at), b.instant(earlier.merged_at))
        self.assertEqual(b.instant("not a time"), dt.datetime.min.replace(tzinfo=dt.timezone.utc))


class Repositories(unittest.TestCase):
    """A Lab with a Kinetra submodule: merges before and after the tag v0.1.0, in both."""

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        base = Path(self.temp.name)
        self.kinetra = base / "kinetra"
        init(self.kinetra)
        merge(self.kinetra, 10, 0, {"docs/media/old.gif": GIF})
        self.lab = base / "lab"
        init(self.lab)
        run(self.lab, "-c", "protocol.file.allow=always", "submodule", "add", "-q",
            str(self.kinetra), b.SUBMODULE)
        run(self.lab, "commit", "-q", "-m", "submodule", when=0)
        merge(self.lab, 1, 1, {"docs/media/first-clip.gif": GIF})
        run(self.lab, "tag", "v0.1.0")
        merge(self.kinetra, 11, 2, {"docs/media/engine-clip.gif": GIF})
        merge(self.kinetra, 12, 3)
        sub = self.lab / b.SUBMODULE
        run(sub, "fetch", "-q", "origin")
        run(sub, "checkout", "-q", "origin/main")
        run(self.lab, "switch", "-q", "-c", "pointer")
        run(self.lab, "add", b.SUBMODULE)
        run(self.lab, "commit", "-q", "-m", "record Kinetra main", when=4)
        run(self.lab, "switch", "-q", "main")
        run(self.lab, "merge", "-q", "--no-ff", "-m",
            "Merge pull request #2 from SMB-M87/chore/kinetra-pointer", "pointer", when=4)
        merge(self.lab, 3, 5, {"docs/media/second-clip.gif": GIF, "docs/media/still.png": b"p"})

    def tearDown(self):
        self.temp.cleanup()

    def test_merges_since_the_version_in_both_repositories_newest_first(self):
        found = b.all_merges(self.lab, "v0.1.0")
        self.assertEqual([(m.repo, m.number) for m in found],
                         [(b.LAB_REPO, 3), (b.KINETRA_REPO, 12), (b.KINETRA_REPO, 11)])

    def test_pointer_pull_requests_are_left_out(self):
        self.assertNotIn(2, [m.number for m in b.merges(self.lab, b.LAB_REPO, None)])

    def test_clips_newest_first_with_what_is_new(self):
        shown = b.all_clips(self.lab, "v0.1.0")
        self.assertEqual([(c.name, c.new) for c in shown],
                         [("second-clip.gif", True), ("kinetra-engine-clip.gif", True),
                          ("first-clip.gif", False), ("kinetra-old.gif", False)])

    def test_versions_and_earlier_counts(self):
        self.assertEqual(b.versions(self.lab), ["v0.1.0"])
        self.assertEqual([(v.tag, v.merges) for v in b.earlier_versions(self.lab, ["v0.1.0"])],
                         [("v0.1.0", 2)])

    def test_build_writes_an_escaped_page_with_its_clips(self):
        def fetch(repo: str, number: int) -> dict:
            made = pull(repo, number)
            if number == 3:
                made["title"] = "<script>alert(1)</script> & more"
            return made

        out = Path(self.temp.name) / "site" / "progress"
        page = b.build(self.lab, out, fetch, dt.datetime(2026, 12, 11, 21, 0, tzinfo=dt.timezone.utc))
        text = page.read_text(encoding="utf-8")
        self.assertIn("&lt;script&gt;alert(1)&lt;/script&gt; &amp; more", text)
        self.assertNotIn("<script", text)
        self.assertIn("Merged since v0.1.0 (3)", text)
        self.assertIn('href="../"', text)
        self.assertIn("Kinetra #12", text)
        self.assertIn("Change 11 does one thing. It helps.", text)
        self.assertIn("releases/tag/v0.1.0", text)
        self.assertNotIn("coverage", text)
        self.assertNotIn("../bench/", text)
        self.assertNotIn("../main/", text)
        self.assertEqual(sorted(p.name for p in (out / "clips").iterdir()),
                         ["first-clip.gif", "kinetra-engine-clip.gif", "kinetra-old.gif",
                          "second-clip.gif"])

    def test_links_the_coverage_report_when_the_site_has_it(self):
        out = Path(self.temp.name) / "site" / "progress"
        text = b.build(self.lab, out, pull, coverage=True).read_text(encoding="utf-8")
        self.assertIn('<a href="../coverage/">Test coverage</a>', text)
        self.assertIn('Downloads</a><a href="../coverage/">', text)

    def test_links_the_experiment_history_when_the_site_has_it(self):
        out = Path(self.temp.name) / "site" / "progress"
        text = b.build(self.lab, out, pull, coverage=True, bench=True).read_text(encoding="utf-8")
        self.assertIn('Test coverage</a><a href="../bench/">Experiment results</a>', text)

    def test_links_the_newest_merge_when_the_site_has_it(self):
        out = Path(self.temp.name) / "site" / "progress"
        text = b.build(self.lab, out, pull, main=True).read_text(encoding="utf-8")
        self.assertIn('Play in your browser</a><a href="../main/">Play the newest merge</a>', text)

    def test_an_unreadable_pull_request_keeps_its_card(self):
        def fetch(repo: str, number: int) -> dict:
            if number == 12:
                raise subprocess.CalledProcessError(1, ["gh"])
            return pull(repo, number)

        made = b.cards(b.all_merges(self.lab, "v0.1.0"), fetch)
        self.assertEqual((made[1].title, made[1].summary, made[1].url),
                         ("#12", "", "https://github.com/SMB-M87/Kinetra/pull/12"))

    def test_without_a_version(self):
        run(self.lab, "tag", "-d", "v0.1.0")
        out = Path(self.temp.name) / "page"
        out.mkdir()
        (out / "keep.txt").write_text("mine")
        text = b.build(self.lab, out, pull).read_text(encoding="utf-8")
        self.assertTrue((out / "keep.txt").is_file())
        self.assertIn("Merged so far (5)", text)
        self.assertNotIn("Earlier versions", text)


if __name__ == "__main__":
    unittest.main()
