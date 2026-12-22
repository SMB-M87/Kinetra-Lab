from __future__ import annotations

import contextlib
import datetime as dt
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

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
        body = ("## What and why\n\nCloses #528\n\n`tidy_changed.py --sarif FILE` also writes the "
                "findings as SARIF, and CI's `clang-tidy` entry uploads it with "
                "`github/codeql-action/upload-sarif@v4` under category `clang-tidy`. The failed step "
                "stays the gate.\n\n## Release video\n")
        self.assertEqual(b.summary(body), "tidy_changed.py --sarif FILE also writes the findings "
                         "as SARIF, and CI's clang-tidy entry uploads it with "
                         "github/codeql-action/upload-sarif@v4 under category clang-tidy. The failed "
                         "step stays the gate.")


def milestone(title: str, done: int, left: int, description: str | None = None) -> dict:
    return {"title": title, "closed_issues": done, "open_issues": left, "description": description,
            "html_url": f"https://github.com/m/{title}"}


def issue(title: str, **more) -> dict:
    return {"title": title, "html_url": "https://github.com/i", **more}


class ThePlan(unittest.TestCase):
    def read(self, answers: dict[str, list]):
        def reader(path: str) -> list:
            for start, answer in answers.items():
                if path.startswith(f"repos/{start}?"):
                    return answer
            raise subprocess.CalledProcessError(1, ["gh"])
        return reader

    def test_the_next_version_counts_both_repositories_and_later_ones_follow_in_order(self):
        made = b.plan(self.read({
            f"{b.LAB_REPO}/milestones": [
                milestone("v0.10.0", 0, 1), milestone("v0.4.0", 0, 4, "Every lab in 2.5D. **In pencil:** x."),
                milestone("v0.3.0", 3, 1, "**Playable** in [the browser](https://x.y) too. More."),
                milestone("v0.2.0", 9, 1), milestone("Ideas", 0, 1)],
            f"{b.LAB_REPO}/issues": [],
            f"{b.KINETRA_REPO}/milestones": [milestone("v0.3.0", 2, 4), milestone("v0.5.0", 1, 1)],
            f"{b.KINETRA_REPO}/issues": []}), "v0.2.3")
        self.assertEqual([(m.version, m.theme, m.done, m.total) for m in made.milestones],
                         [("v0.3.0", "Playable in the browser too.", 5, 10),
                          ("v0.4.0", "Every lab in 2.5D.", 0, 4), ("v0.10.0", "", 0, 1)])

    def test_work_in_progress_leaves_out_parents_pull_requests_and_the_sprint_log(self):
        made = b.plan(self.read({
            f"{b.LAB_REPO}/milestones": [], f"{b.KINETRA_REPO}/milestones": [],
            f"{b.LAB_REPO}/issues": [issue("A lab issue", sub_issues_summary={"total": 0}),
                                     issue("An epic", sub_issues_summary={"total": 3}),
                                     issue("v0.3.0 sprint log"), issue("A pull", pull_request={})],
            f"{b.KINETRA_REPO}/issues": [issue("An engine issue")]}), None)
        self.assertEqual([t.title for t in made.tasks], ["A lab issue", "An engine issue"])

    def test_an_unreadable_plan_leaves_the_block_out(self):
        made = b.plan(self.read({}), None)
        self.assertEqual(made, b.Plan([], []))
        self.assertEqual(b.render_plan(made), [])

    def test_the_block_is_escaped_and_shows_the_share_done(self):
        text = "\n".join(b.render_plan(b.Plan(
            [b.Milestone("v0.3.0", "A <b> theme", "https://m", 3, 4), b.Milestone("v0.4.0", "", "https://n", 0, 0)],
            [b.Task("<script>x</script>", "https://i")])))
        self.assertIn("A &lt;b&gt; theme", text)
        self.assertIn("width: 75%", text)
        self.assertIn("3 of 4 issues done", text)
        self.assertNotIn("<script", text)
        self.assertIn('<a href="https://n">v0.4.0</a></p>', text)

    def test_a_version_that_is_out_is_not_in_the_making(self):
        made = b.plan(self.read({
            f"{b.LAB_REPO}/milestones": [milestone("v0.9.0", 5, 1), milestone("v0.10.0", 5, 1),
                                         milestone("v0.10.1", 0, 2)],
            f"{b.LAB_REPO}/issues": [], f"{b.KINETRA_REPO}/milestones": [],
            f"{b.KINETRA_REPO}/issues": []}), "v0.10.0")
        self.assertEqual([m.version for m in made.milestones], ["v0.10.1"])

    def test_one_unreadable_repository_warns_and_keeps_the_other(self):
        warned = io.StringIO()
        with contextlib.redirect_stderr(warned):
            made = b.plan(self.read({f"{b.LAB_REPO}/milestones": [milestone("v0.3.0", 3, 1)],
                                     f"{b.LAB_REPO}/issues": [issue("A lab issue")]}), "v0.2.3")
        self.assertEqual([(m.done, m.total) for m in made.milestones], [(3, 4)])
        self.assertEqual([t.title for t in made.tasks], ["A lab issue"])
        self.assertEqual(warned.getvalue().count("::warning"), 2)
        self.assertIn(f"{b.KINETRA_REPO}/milestones", warned.getvalue())

    def test_the_bar_is_full_only_when_every_issue_is_done(self):
        def block(done: int, total: int) -> str:
            return "\n".join(b.render_plan(b.Plan([b.Milestone("v0.3.0", "", "https://m", done, total)], [])))

        self.assertIn("width: 0%", block(0, 3))
        self.assertIn("width: 99%", block(199, 200))
        self.assertIn("width: 100%", block(200, 200))
        self.assertNotIn("issues done", block(0, 0))
        self.assertIn(">v0.3.0</a>", block(0, 0))


class Days(unittest.TestCase):
    def test_changes_are_grouped_by_utc_day_with_only_the_newest_open(self):
        def card(number: int, when: str) -> b.Card:
            return b.Card(b.LAB_REPO, number, f"c{number}", "", "https://p", when)

        text = b.render("v0.1.0", [card(3, "2026-12-11T08:00:00Z"), card(2, "2026-12-11T00:30:00+01:00"),
                                   card(1, "2026-12-10T09:00:00Z")], [], [], "a" * 40,
                        dt.datetime(2026, 12, 11, tzinfo=dt.timezone.utc))
        self.assertIn("<details open><summary>11 Dec 2026 · 1 change</summary>", text)
        self.assertIn("<details><summary>10 Dec 2026 · 2 changes</summary>", text)
        self.assertEqual(text.count("<details"), 2)
        self.assertIn('<a href="#merged">3 merged</a>', text)

    def test_every_change_stands_once_under_its_own_day(self):
        made = [b.Card(b.LAB_REPO, number, f"c{number}", "", "https://p", when) for number, when in
                ((4, "2027-01-01T00:00:00Z"), (3, "2026-12-31T23:59:59Z"),
                 (2, "2027-01-01T00:30:00Z"), (1, "2025-12-31T12:00:00Z"))]
        text = b.render(None, made, [], [], "a" * 40, dt.datetime(2027, 1, 1, tzinfo=dt.timezone.utc))
        groups = [group.split("</details>")[0] for group in text.split("<details")[1:]]
        self.assertEqual([[n for n in range(1, 5) if f"Kinetra-Lab #{n}<" in group] for group in groups],
                         [[2, 4], [3], [1]])
        self.assertEqual(text.count("<article>"), 4)

    def test_nothing_merged_yet_has_no_days(self):
        text = b.render("v0.1.0", [], [], [], "a" * 40, dt.datetime(2026, 12, 11, tzinfo=dt.timezone.utc))
        self.assertIn('<a href="#merged">0 merged</a>', text)
        self.assertIn('id="merged"', text)
        self.assertIn("Nothing merged yet.", text)
        self.assertNotIn("<details", text)


class Times(unittest.TestCase):
    def test_merges_sort_by_the_moment_not_the_text(self):
        later = b.Merge(b.LAB_REPO, 1, "2026-12-11T21:30:00+00:00")
        earlier = b.Merge(b.KINETRA_REPO, 2, "2026-12-11T22:00:00+01:00")
        self.assertGreater(b.instant(later.merged_at), b.instant(earlier.merged_at))
        self.assertEqual(b.instant("not a time"), dt.datetime.min.replace(tzinfo=dt.timezone.utc))


class Repositories(unittest.TestCase):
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
        self.assertEqual(sorted(p.name for p in (out / "clips").iterdir()),
                         ["first-clip.gif", "kinetra-engine-clip.gif", "kinetra-old.gif",
                          "second-clip.gif"])

    def test_the_readmes_videos_newest_first_with_their_pictures(self):
        (self.lab / "README.md").write_text(
            "| [![First & old](docs/media/still.png)](https://youtu.be/aaa-1) "
            "| [![Second](docs/media/gone.png)](https://youtu.be/bbb) "
            "| [![Third](docs/media/still.png)](https://youtu.be/c_c) "
            "| [![No video](docs/media/still.png)](https://example.com/x) |\n", encoding="utf-8")
        out = Path(self.temp.name) / "site" / "progress"
        text = b.build(self.lab, out, pull).read_text(encoding="utf-8")
        self.assertEqual([v.title for v in b.videos(self.lab)], ["Third", "First & old"])
        self.assertIn('<a href="https://youtu.be/aaa-1"><img src="videos/still.png"', text)
        self.assertIn("First &amp; old", text)
        self.assertTrue((out / "videos" / "still.png").is_file())

    def test_a_video_that_left_the_readme_takes_its_picture_along(self):
        out = Path(self.temp.name) / "site" / "progress"
        readme = self.lab / "README.md"
        readme.write_text("[![Tour](docs/media/still.png)](https://youtu.be/a)", encoding="utf-8")
        b.build(self.lab, out, pull)
        self.assertTrue((out / "videos" / "still.png").is_file())
        readme.write_text("No videos.", encoding="utf-8")
        text = b.build(self.lab, out, pull).read_text(encoding="utf-8")
        self.assertNotIn("<h2>Videos</h2>", text)
        self.assertEqual(list((out / "videos").iterdir()), [])

    def test_the_command_reads_the_plan_from_github(self):
        real = subprocess.run

        def answer(path: str):
            repo, _, rest = path.removeprefix("repos/SMB-M87/").partition("/")
            if rest.startswith("pulls/"):
                return pull(f"SMB-M87/{repo}", int(rest.removeprefix("pulls/")))
            if rest.startswith("milestones?"):
                self.assertIn("state=open", rest)
                return [milestone("v0.1.0", 1, 1), milestone("v0.2.0", 2, 3, "The next one. More.")]
            self.assertIn("labels=now", rest)
            self.assertIn("state=open", rest)
            return [issue(f"Work in {repo}")]

        def fake(command, **options):
            if command[0] != "gh":
                return real(command, **options)
            return subprocess.CompletedProcess(command, 0, json.dumps(answer(command[-1])), "")

        out = Path(self.temp.name) / "site" / "progress"
        with mock.patch.object(subprocess, "run", fake), contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(b.main(["--root", str(self.lab), "--out", str(out)]), 0)
        text = (out / "index.html").read_text(encoding="utf-8")
        self.assertIn('In the making: <a href="https://github.com/m/v0.2.0">v0.2.0</a>', text)
        self.assertIn("<p>The next one.</p>", text)
        self.assertIn("4 of 10 issues done", text)
        self.assertIn("Work in Kinetra-Lab<", text)
        self.assertIn("Work in Kinetra<", text)
        self.assertNotIn("/m/v0.1.0", text)

    def test_this_repositorys_readme_has_its_videos(self):
        self.assertGreaterEqual(len(b.videos(Path(__file__).resolve().parents[3])), 3)

    def test_links_the_coverage_report_when_the_site_has_it(self):
        out = Path(self.temp.name) / "site" / "progress"
        text = b.build(self.lab, out, pull, coverage=True).read_text(encoding="utf-8")
        self.assertIn('<a href="../coverage/">Test coverage</a>', text)
        self.assertIn('Downloads</a><a href="../coverage/">', text)

    def test_links_the_experiment_history_when_the_site_has_it(self):
        out = Path(self.temp.name) / "site" / "progress"
        text = b.build(self.lab, out, pull, coverage=True, bench=True).read_text(encoding="utf-8")
        self.assertIn('Test coverage</a><a href="../bench/">Experiment results</a>', text)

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
