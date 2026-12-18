"""Unit tests of windows_watch.py, with GitHub replaced by a stub that answers from recorded
job lists and remembers the writes."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import windows_watch as w  # noqa: E402

REPO = "owner/lab"
RED_SHA = "b" * 40
GREEN_SHA = "a" * 40


SETUP = "MSYS2"
RETRY = "MSYS2 again after a stalled mirror"
BUILD = "Build and test on Windows"


def job(name: str, conclusion: str | None, failed_step: str | None = None,
        steps: list[tuple[str, str]] | None = None) -> dict:
    """A job of the jobs API; `steps` as (name, conclusion), as ci.yml's windows job names them."""
    if steps is None:
        steps = [(SETUP, "success"), (RETRY, "skipped")]
        if failed_step:
            steps.append((failed_step, "failure"))
    return {"name": name, "conclusion": conclusion,
            "steps": [{"name": n, "conclusion": c} for n, c in steps]}


GREEN = [job("linux (build)", "success"), job("windows (UCRT64)", "success"),
         job("windows (CLANG64)", "success")]
RED = [job("linux (build)", "success"),
       job("windows (UCRT64)", "failure", BUILD),
       job("windows (CLANG64)", "success")]
# Both setup attempts stalled: the retry is the step that failed the job.
STALL = [job("windows (UCRT64)", "failure",
             steps=[(SETUP, "failure"), (RETRY, "failure"), (BUILD, "skipped")]),
         job("windows (CLANG64)", "success")]
# The first setup stalled, the retry passed and the build broke: the build is the cause.
BREAK_AFTER_RETRY = [job("windows (UCRT64)", "failure",
                         steps=[(SETUP, "failure"), (RETRY, "success"), (BUILD, "failure")]),
                     job("windows (CLANG64)", "success")]
CANCELLED = [job("linux (build)", "cancelled"), job("windows (UCRT64)", "cancelled"),
             job("windows (CLANG64)", "success")]
DOCS_ONLY = [job("changes", "success"), job("windows (${{ matrix.msystem }})", "skipped")]


class Stub:
    """Answers `gh api` paths from recorded data and records every write."""

    def __init__(self, jobs: dict[int, list[dict]], issues: list[dict] | None = None,
                 earlier: list[tuple[int, str]] | None = None) -> None:
        self.jobs = jobs
        self.issues = issues or []
        self.earlier = earlier or []
        self.writes: list[tuple[str, str, dict]] = []

    def __call__(self, path: str, method: str = "GET", fields: dict | None = None) -> object:
        if method != "GET":
            self.writes.append((method, path, fields or {}))
            return {"number": 900}
        if "/jobs?" in path:
            run = int(path.split("/runs/")[1].split("/")[0])
            return {"jobs": self.jobs[run]}
        if "/issues?" in path:
            return self.issues
        if "/workflows/" in path:
            return {"workflow_runs": [{"id": i, "head_sha": s} for i, s in self.earlier]}
        if "/compare/" in path:
            return {"commits": [{"commit": {"message": "Merge pull request #12 from o/x\n\nt"}},
                                {"commit": {"message": "fix: a commit inside it"}},
                                {"commit": {"message": "Merge pull request #13 from o/y"}}]}
        raise AssertionError(f"unexpected path {path}")


def run(stub: Stub, run_id: int, sha: str = RED_SHA) -> str | None:
    return w.watch(stub, REPO, run_id, sha, log=lambda _: None)


class StateTests(unittest.TestCase):
    def test_states(self) -> None:
        self.assertEqual(w.windows_state(GREEN), "green")
        self.assertEqual(w.windows_state(RED), "red")
        self.assertEqual(w.windows_state(STALL), "red")
        self.assertEqual(w.windows_state(CANCELLED), "none")
        self.assertEqual(w.windows_state(DOCS_ONLY), "none")
        self.assertEqual(w.windows_state([job("linux (build)", "failure")]), "none")

    def test_decide_never_opens_a_second_issue(self) -> None:
        self.assertEqual(w.decide("red", None), "open")
        self.assertIsNone(w.decide("red", 7))
        self.assertEqual(w.decide("green", 7), "close")
        self.assertIsNone(w.decide("green", None))
        self.assertIsNone(w.decide("none", 7))
        self.assertIsNone(w.decide("none", None))


class WatchTests(unittest.TestCase):
    def test_a_red_run_opens_one_issue_naming_the_range(self) -> None:
        stub = Stub({50: RED, 49: CANCELLED, 48: GREEN, 47: GREEN},
                    earlier=[(50, RED_SHA), (49, "c" * 40), (48, GREEN_SHA), (47, "d" * 40)])
        self.assertEqual(run(stub, 50), "open")
        self.assertEqual(len(stub.writes), 1)
        method, path, fields = stub.writes[0]
        self.assertEqual((method, path), ("POST", f"repos/{REPO}/issues"))
        self.assertEqual(fields["title"], w.TITLE)
        self.assertEqual(fields["labels"], ["now"])
        body = fields["body"]
        self.assertIn(f"`windows (UCRT64)`: step \"{BUILD}\"", body)
        self.assertNotIn("CLANG64)`: step", body)
        self.assertIn(f"compare/{GREEN_SHA}...{RED_SHA}", body)
        self.assertIn("#12, #13", body)
        self.assertIn("/actions/runs/50", body)

    def test_a_red_run_with_an_open_issue_writes_nothing(self) -> None:
        stub = Stub({51: RED}, issues=[{"number": 7, "title": w.TITLE}])
        self.assertIsNone(run(stub, 51))
        self.assertEqual(stub.writes, [])

    def test_a_pull_request_with_the_title_is_not_the_issue(self) -> None:
        stub = Stub({52: GREEN}, issues=[{"number": 8, "title": w.TITLE, "pull_request": {}}])
        self.assertIsNone(run(stub, 52))
        self.assertEqual(stub.writes, [])

    def test_a_green_run_closes_the_open_issue(self) -> None:
        stub = Stub({53: GREEN}, earlier=[(53, GREEN_SHA)], issues=[{"number": 7, "title": "other"},
                                         {"number": 9, "title": w.TITLE}])
        self.assertEqual(run(stub, 53, GREEN_SHA), "close")
        self.assertEqual([(m, p) for m, p, _ in stub.writes],
                         [("POST", f"repos/{REPO}/issues/9/comments"),
                          ("PATCH", f"repos/{REPO}/issues/9")])
        self.assertEqual(stub.writes[1][2]["state"], "closed")

    def test_a_cancelled_or_docs_only_run_writes_nothing(self) -> None:
        for jobs in (CANCELLED, DOCS_ONLY):
            stub = Stub({54: jobs}, issues=[{"number": 9, "title": w.TITLE}])
            self.assertIsNone(run(stub, 54))
            self.assertEqual(stub.writes, [])

    def test_a_stall_after_the_retry_counts_and_says_so(self) -> None:
        stub = Stub({55: STALL, 54: GREEN}, earlier=[(55, RED_SHA), (54, GREEN_SHA)])
        self.assertEqual(run(stub, 55), "open")
        self.assertIn(f"`windows (UCRT64)`: step \"{RETRY}\"", stub.writes[0][2]["body"])

    def test_a_break_after_a_retried_setup_names_the_break(self) -> None:
        stub = Stub({57: BREAK_AFTER_RETRY, 56: GREEN}, earlier=[(57, RED_SHA), (56, GREEN_SHA)])
        self.assertEqual(run(stub, 57), "open")
        body = stub.writes[0][2]["body"]
        self.assertIn(f"`windows (UCRT64)`: step \"{BUILD}\"", body)
        self.assertNotIn(f"step \"{SETUP}\"", body)

    def test_a_rerun_of_an_older_run_decides_nothing(self) -> None:
        # Run 60 turned green on a rerun, but run 61 of a newer commit of main is red.
        stub = Stub({60: GREEN, 61: RED}, issues=[{"number": 9, "title": w.TITLE}],
                    earlier=[(61, RED_SHA), (60, GREEN_SHA)])
        self.assertIsNone(run(stub, 60, GREEN_SHA))
        self.assertEqual(stub.writes, [])
        # Run 62 turned red on a rerun while run 63 of main's head is green.
        stub = Stub({62: RED, 63: GREEN}, earlier=[(63, GREEN_SHA), (62, RED_SHA)])
        self.assertIsNone(run(stub, 62))
        self.assertEqual(stub.writes, [])

    def test_a_newer_run_without_windows_does_not_stop_the_decision(self) -> None:
        stub = Stub({64: GREEN, 65: DOCS_ONLY}, issues=[{"number": 9, "title": w.TITLE}],
                    earlier=[(65, "f" * 40), (64, GREEN_SHA)])
        self.assertEqual(run(stub, 64, GREEN_SHA), "close")

    def test_no_green_run_in_reach(self) -> None:
        stub = Stub({56: RED, 55: RED}, earlier=[(56, RED_SHA), (55, "e" * 40)])
        self.assertEqual(run(stub, 56), "open")
        self.assertIn(f"last {w.LOOKBACK} runs", stub.writes[0][2]["body"])

    def test_merged_pulls_are_capped(self) -> None:
        pulls = [f"#{n}" for n in range(w.MAX_LISTED + 5)]
        body = w.issue_body(REPO, 1, RED_SHA, [("windows (UCRT64)", "s")], GREEN_SHA, pulls)
        self.assertIn("and 5 more", body)

    def test_the_issue_sends_the_worker_to_its_own_run_not_to_a_label(self) -> None:
        # Every pull request runs both entries (#1000), so no label is needed to reproduce.
        body = w.issue_body(REPO, 1, RED_SHA, [("windows (UCRT64)", "s")], GREEN_SHA, [])
        self.assertNotIn("label `windows`", body)
        self.assertNotIn("runs only `windows (CLANG64)`", body)
        self.assertIn("docs/windows.md#continuous-integration", body)

    def test_the_issue_links_a_heading_that_exists(self) -> None:
        docs = Path(__file__).resolve().parents[3] / "docs" / "windows.md"
        self.assertIn("\n## Continuous integration\n", docs.read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
