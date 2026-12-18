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
        self.assertEqual(w.main_state(GREEN), "green")
        self.assertEqual(w.main_state(RED), "red")
        self.assertEqual(w.main_state(STALL), "red")
        self.assertEqual(w.main_state(CANCELLED), "none")
        self.assertEqual(w.main_state(DOCS_ONLY), "none")
        self.assertEqual(w.main_state([job("linux (build)", "failure")]), "red")

    def test_every_job_of_main_counts_but_bench_and_checks(self) -> None:
        for name in ("linux (sanitizers)", "linux (fuzz)", "linux (coverage)", "web"):
            with self.subTest(name=name):
                self.assertEqual(w.main_state(GREEN + [job(name, "failure", "Run it")]), "red")
        for name in ("bench", "checks"):
            with self.subTest(name=name):
                self.assertEqual(w.main_state(GREEN + [job(name, "failure", "Run it")]), "green")
        self.assertEqual(w.main_state(GREEN + [job("linux (fuzz)", "timed_out")]), "red")

    def test_a_cancelled_job_beside_green_builds_is_no_verdict(self) -> None:
        self.assertEqual(w.main_state(GREEN + [job("linux (coverage)", "cancelled")]), "none")

    def test_infrastructure_steps(self) -> None:
        for step in ("Install Ubuntu's packages", RETRY, "Set up job", "(no step named)",
                     "Restore the compiler cache"):
            self.assertTrue(w.is_infra(step), step)
        for step in (BUILD, "Soak and slow tests (main and manual runs only)",
                     "Fuzz the blueprint loaders (fuzz preset, libFuzzer, 20 seconds)"):
            self.assertFalse(w.is_infra(step), step)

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
        body = stub.writes[0][2]["body"]
        self.assertIn(f"`windows (UCRT64)`: step \"{RETRY}\" (infrastructure)", body)
        self.assertIn("Every failure is infrastructure", body)

    def test_a_timed_out_job_names_the_running_step_and_is_a_break(self) -> None:
        soak = "Soak and slow tests (main and manual runs only)"
        hung = job("linux (build)", "timed_out", steps=[("Install Ubuntu's packages", "success"),
                                                         (soak, "cancelled")])
        stub = Stub({59: [hung], 54: GREEN}, earlier=[(59, RED_SHA), (54, GREEN_SHA)])
        self.assertEqual(run(stub, 59), "open")
        body = stub.writes[0][2]["body"]
        self.assertIn(f"`linux (build)`: step \"{soak} (timed out)\"\n", body)
        self.assertNotIn("infrastructure", body)
        self.assertEqual(w.failures([job("web", "timed_out", steps=[])]), [("web", "(timed out)")])
        self.assertFalse(w.is_infra("(timed out)"))
        self.assertTrue(w.is_infra("MSYS2 again after a stalled mirror (timed out)"))

    def test_a_break_beside_a_stall_is_not_only_infrastructure(self) -> None:
        jobs = STALL + [job("linux (sanitizers)", "failure",
                            steps=[("AddressSanitizer and UndefinedBehaviorSanitizer", "failure")])]
        stub = Stub({58: jobs, 54: GREEN}, earlier=[(58, RED_SHA), (54, GREEN_SHA)])
        self.assertEqual(run(stub, 58), "open")
        body = stub.writes[0][2]["body"]
        self.assertIn("`linux (sanitizers)`: step \"AddressSanitizer and UndefinedBehaviorSanitizer\"\n", body)
        self.assertNotIn("Every failure is infrastructure", body)

    def test_a_red_sanitizer_run_opens_the_issue_and_a_green_run_closes_it(self) -> None:
        red = GREEN + [job("linux (sanitizers)", "failure",
                           steps=[("AddressSanitizer and UndefinedBehaviorSanitizer", "failure")])]
        stub = Stub({70: red, 69: GREEN}, earlier=[(70, RED_SHA), (69, GREEN_SHA)])
        self.assertEqual(run(stub, 70), "open")
        self.assertEqual(stub.writes[0][2]["title"], "CI red on main")
        self.assertIn(f"compare/{GREEN_SHA}...{RED_SHA}", stub.writes[0][2]["body"])
        stub = Stub({71: GREEN}, earlier=[(71, GREEN_SHA)], issues=[{"number": 9, "title": w.TITLE}])
        self.assertEqual(run(stub, 71, GREEN_SHA), "close")

    def test_an_open_issue_with_the_old_title_is_still_the_issue(self) -> None:
        stub = Stub({72: GREEN}, earlier=[(72, GREEN_SHA)],
                    issues=[{"number": 970, "title": "Windows red on main"}])
        self.assertEqual(run(stub, 72, GREEN_SHA), "close")
        self.assertEqual(stub.writes[1][1], f"repos/{REPO}/issues/970")
        stub = Stub({73: RED}, issues=[{"number": 970, "title": "Windows red on main"}])
        self.assertIsNone(run(stub, 73))
        self.assertEqual(stub.writes, [])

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



# Job and step names as ci.yml gives them in the jobs API (recorded from runs of main on
# 2026-12-18), for the tester's cases below.
LINUX_BUILD_STEP = ("Full build and test (applications, engine and Lab warnings as errors, graphics "
                    "tests and smoke runs with software OpenGL)")
COVERAGE_STEP = "Logic suites with coverage counters (coverage preset, without soak runs)"
CHECKS_STEP = "Linux and Windows passed or the documentation check passed"
SAVE_CACHE = "Save the compiler cache (main only)"


def main_run(**failed: list[tuple[str, str]]) -> list[dict]:
    """Every job of a run of main, all passed, but those in `failed` (job name -> its steps)."""
    names = ["changes", "linux (build)", "linux (clang-tidy)", "linux (sanitizers)", "linux (fuzz)",
             "linux (coverage)", "windows (UCRT64)", "windows (CLANG64)", "web", "bench"]
    jobs = [job(n, "failure", steps=failed[n]) if n in failed else job(n, "success") for n in names]
    checks = [(CHECKS_STEP, "failure")] if failed else [(CHECKS_STEP, "success")]
    return jobs + [job("checks", "failure" if failed else "success", steps=checks)]


class TesterTests(unittest.TestCase):
    """Cases from the tester session of SMB-M87/Kinetra-Lab#1021, from the contract in
    tools/ci/README.md and SMB-M87/Kinetra#429."""

    def test_a_failed_changes_job_turns_main_red(self) -> None:
        # The changes job runs the docs links, the mathematics check and the explain cards: a
        # docs-only push that breaks them is a red main too.
        jobs = main_run(changes=[("Documentation links (no build needed)", "failure")])
        stub = Stub({80: jobs, 79: main_run()}, earlier=[(80, RED_SHA), (79, GREEN_SHA)])
        self.assertEqual(run(stub, 80), "open")
        body = stub.writes[0][2]["body"]
        self.assertIn("- `changes`: step \"Documentation links (no build needed)\"\n", body)

    def test_the_recorded_coverage_break_of_main_opens_one_issue_naming_only_coverage(self) -> None:
        # Run 50301853758 of main: coverage failed, and checks with it; checks is never named.
        red = main_run(**{"linux (coverage)": [(COVERAGE_STEP, "failure"),
                                               ("Coverage report (gcovr)", "skipped"),
                                               ("Upload the coverage report", "skipped")]})
        docs_only = [job("changes", "success"), job("checks", "success"),
                     job("linux (${{ matrix.check }})", "skipped"),
                     job("windows (${{ matrix.msystem }})", "skipped"),
                     job("web", "skipped"), job("bench", "skipped")]
        stub = Stub({90: red, 89: main_run(), 91: docs_only},
                    earlier=[(91, "f" * 40), (90, RED_SHA), (89, GREEN_SHA)])
        self.assertEqual(run(stub, 90), "open")
        self.assertEqual(len(stub.writes), 1)
        body = stub.writes[0][2]["body"]
        self.assertIn(f"- `linux (coverage)`: step \"{COVERAGE_STEP}\"\n", body)
        self.assertNotIn("`checks`", body)
        self.assertNotIn("infrastructure", body.split("\n\n")[1])
        self.assertIn(f"compare/{GREEN_SHA}...{RED_SHA}", body)

    def test_a_web_break_is_a_break_and_its_sdk_install_is_infrastructure(self) -> None:
        smoke = "Browser smoke test (headless Chromium, WebGL 2 on SwiftShader)"
        self.assertEqual(w.failures(main_run(web=[(smoke, "failure")])), [("web", smoke)])
        self.assertFalse(w.is_infra(smoke))
        self.assertTrue(w.is_infra("Install the Emscripten SDK"))
        self.assertTrue(w.is_infra("Restore the Emscripten SDK"))

    def test_a_job_cancelled_beside_a_break_leaves_main_red_and_unnamed(self) -> None:
        # Before #915 a newer run of main cancelled the sanitizers of an older one.
        jobs = main_run(**{"windows (UCRT64)": [(BUILD, "failure")]})
        jobs = [job(j["name"], "cancelled", steps=[(SAVE_CACHE, "cancelled")])
                if j["name"] == "linux (sanitizers)" else j for j in jobs]
        self.assertEqual(w.main_state(jobs), "red")
        self.assertEqual(w.failures(jobs), [("windows (UCRT64)", BUILD)])

    def test_a_break_with_a_failed_step_after_it_is_not_only_infrastructure(self) -> None:
        # The cache is saved and the tidy findings uploaded with !cancelled(), also after a
        # break; when such a step fails too, the break is still the job's cause and needs a worker.
        jobs = main_run(**{"linux (build)": [(LINUX_BUILD_STEP, "failure"), (SAVE_CACHE, "failure")]})
        stub = Stub({95: jobs, 94: main_run()}, earlier=[(95, RED_SHA), (94, GREEN_SHA)])
        self.assertEqual(run(stub, 95), "open")
        body = stub.writes[0][2]["body"]
        self.assertIn(f"- `linux (build)`: step \"{LINUX_BUILD_STEP}\"\n", body)
        self.assertNotIn("Every failure is infrastructure", body)

    def test_the_titles_are_the_ones_kinetras_merge_gate_refuses_on(self) -> None:
        # merge_pr.py refuses other merges while an issue with one of WATCH_TITLES is open: a
        # title only one side knows would let merges through a red main.
        import ast
        merge_pr = Path(__file__).resolve().parents[3] / "external/Kinetra/tools/merge_pr.py"
        if not merge_pr.is_file():
            self.skipTest("the Kinetra submodule is not checked out")
        tree = ast.parse(merge_pr.read_text(encoding="utf-8"))
        titles = [ast.literal_eval(n.value) for n in tree.body if isinstance(n, ast.Assign)
                  and any(getattr(t, "id", "") == "WATCH_TITLES" for t in n.targets)]
        if not titles:
            self.skipTest("the Kinetra pointer predates WATCH_TITLES (SMB-M87/Kinetra#456)")
        self.assertEqual(set(titles[0]), {w.TITLE, *w.OLD_TITLES})

if __name__ == "__main__":
    unittest.main()
