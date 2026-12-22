from __future__ import annotations

import itertools
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_pages_publication as publication

ROOT = publication.ROOT
REPO = publication.REPO
FAKE_GH = """#!{python}
import json, os, re, subprocess, sys
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

args = sys.argv[1:]
state = json.loads(Path(os.environ["FAKE_GITHUB"]).read_text(encoding="utf-8"))
if args[:2] == ["run", "download"]:
    folder = Path(args[args.index("--dir") + 1])
    folder.mkdir(parents=True)
    page = "<html><head><title>Kinetra-Lab</title></head><body>run " + args[2] + "</body></html>"
    (folder / "index.html").write_text(page, encoding="utf-8")
    sys.exit(0)
if args[0] != "api":
    sys.exit("unexpected gh call: " + " ".join(args))
url = urlsplit(args[1])
query = {{key: values[0] for key, values in parse_qs(url.query).items()}}
artifacts = re.search(r"/actions/runs/(\\d+)/artifacts$", url.path)
if url.path.endswith("/git/ref/heads/main"):
    print(state["main"])
elif "/compare/" in url.path and state.get("compare") == "down":
    sys.exit("HTTP 502\\nBad gateway")
elif "/compare/" in url.path:
    base, head = url.path.rsplit("/", 1)[1].split("...")
    if subprocess.run(["git", "cat-file", "-e", base + "^{{commit}}"], capture_output=True).returncode:
        sys.exit("HTTP 404: no common ancestor")
    within = [subprocess.run(["git", "merge-base", "--is-ancestor", *pair]).returncode == 0
              for pair in ((base, head), (head, base))]
    print({{(True, True): "identical", (True, False): "ahead", (False, True): "behind",
           (False, False): "diverged"}}[tuple(within)])
elif url.path.endswith("/actions/workflows/ci.yml/runs"):
    for run in state["runs"]:
        if query.get("status", run["conclusion"]) in (run["conclusion"], "completed"):
            print(run["id"], run["head_sha"], run["updated_at"])
elif artifacts:
    run = next(run for run in state["runs"] if run["id"] == int(artifacts.group(1)))
    print(1 if run["web"] else 0)
elif url.path.endswith("/releases"):
    print()
else:
    sys.exit("unexpected gh api call: " + args[1])
"""



class Site(BaseHTTPRequestHandler):
    def do_GET(self) -> None:
        page = self.server.page
        self.send_response(200 if page else 503)
        if self.server.cut_off:
            self.send_header("Content-Length", str(len(page.encode("utf-8")) + 1))
        self.end_headers()
        self.wfile.write((page or "").encode("utf-8"))

    def log_message(self, *args) -> None:
        pass


@unittest.skipIf(publication.yaml is None, "PyYAML is not installed")
@unittest.skipUnless(shutil.which("bash"), "bash is not installed")
class GreenRerunReachesTheRoot(unittest.TestCase):
    def setUp(self) -> None:
        holder = tempfile.TemporaryDirectory()
        self.addCleanup(holder.cleanup)
        self.folder = Path(holder.name)
        self.after_ci = publication.load(publication.WORKFLOWS / "after-ci.yml")
        self.site = publication.load(publication.WORKFLOWS / "site.yml")
        binaries = self.folder / "bin"
        binaries.mkdir()
        gh = binaries / "gh"
        gh.write_text(FAKE_GH.format(python=sys.executable), encoding="utf-8")
        gh.chmod(0o755)
        self.repo = self.folder / "repo"
        self.repo.mkdir()
        self.state = self.folder / "github.json"
        self.env = {**os.environ, "PATH": f"{binaries}{os.pathsep}{os.environ['PATH']}",
                    "FAKE_GITHUB": str(self.state), "GITHUB_REPOSITORY": REPO, "GH_TOKEN": "none",
                    "no_proxy": "127.0.0.1", "NO_PROXY": "127.0.0.1"}
        self.server = HTTPServer(("127.0.0.1", 0), Site)
        self.server.page = None
        self.server.cut_off = False
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.git("init", "--quiet", "--initial-branch=main")
        for tool in ("tools/ci/pages_gate.py", "tools/progress/main_page.py"):
            target = self.repo / tool
            target.parent.mkdir(parents=True)
            shutil.copy(ROOT / tool, target)
        self.git("add", "tools")
        self.older, self.merge, self.newest = (self.commit(name) for name in
                                               ("older", "merge", "newest"))

    def git(self, *args: str) -> str:
        done = subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.invalid",
                               "-c", "commit.gpgsign=false", *args], cwd=self.repo, check=True,
                              capture_output=True, text=True)
        return done.stdout.strip()

    def commit(self, message: str) -> str:
        self.git("commit", "--quiet", "--allow-empty", "-m", message)
        return self.git("rev-parse", "HEAD")

    def github(self, main: str, *runs: tuple[str, str, bool]) -> None:
        self.git("update-ref", "refs/heads/main", main)
        listed = [{"id": len(runs) - i, "head_sha": sha, "conclusion": conclusion, "web": web,
                   "updated_at": "2026-12-21T23:40:09Z"}
                  for i, (sha, conclusion, web) in enumerate(runs)]
        self.state.write_text(json.dumps({"main": main, "runs": listed}), encoding="utf-8")

    def run_step(self, step: dict, extra: dict[str, str]) -> dict[str, str]:
        output = self.folder / "output"
        output.write_text("", encoding="utf-8")
        temp = Path(tempfile.mkdtemp(dir=self.folder))
        done = subprocess.run(["bash", "-e", "-o", "pipefail", "-c", step["run"]], cwd=self.repo,
                              env={**self.env, **extra, "GITHUB_OUTPUT": str(output),
                                   "GITHUB_STEP_SUMMARY": str(temp / "summary"),
                                   "RUNNER_TEMP": str(temp)}, capture_output=True, text=True)
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        self.printed = done.stdout
        lines = output.read_text(encoding="utf-8").splitlines()
        return dict(line.split("=", 1) for line in lines)

    def completed(self, sha: str, attempt: int, conclusion: str) -> publication.Context:
        context = publication.workflow_run_context(conclusion=conclusion)
        context.github["token"] = "none"
        context.github["event"]["workflow_run"].update(head_sha=sha, run_attempt=attempt)
        return context

    def gate(self, context: publication.Context) -> str:
        steps = self.after_ci["jobs"]["newest"]["steps"]
        step = next(s for s in steps if s.get("id") == "gate")
        self.git("checkout", "--quiet", "--detach", "main")
        extra = {key: str(publication.resolve(value, context)) for key, value in step["env"].items()}
        extra["SITE"] = f"http://127.0.0.1:{self.server.server_port}/"
        return self.run_step(step, extra)["publish"]

    def published(self, sha: str, attempt: int, conclusion: str) -> tuple[str, str] | None:
        context = self.completed(sha, attempt, conclusion)
        return self.build(context) if self.gate(context) == "true" else None

    def build(self, context: publication.Context) -> tuple[str, str]:
        steps = self.site["jobs"]["site"]["steps"]
        checkout = next(s for s in steps if str(s.get("uses", "")).startswith("actions/checkout@"))
        self.git("checkout", "--quiet", "--detach",
                 publication.resolve(checkout["with"]["ref"], context))
        shutil.rmtree(self.repo / "site", ignore_errors=True)
        game = self.run_step(next(s for s in steps if s.get("id") == "game"), {})
        self.assertEqual(game.get("found"), "true")
        page = (self.repo / "site" / "index.html").read_text(encoding="utf-8")
        root = re.search(r"/commit/([0-9a-f]{40})", page)
        self.assertIsNotNone(root)
        self.server.page = page
        return root.group(1), self.git("rev-parse", "HEAD")

    def test_the_root_moves_from_the_older_build_to_the_merge_when_its_rerun_turns_green(self) -> None:
        self.github(self.merge, (self.merge, "failure", True), (self.older, "success", True))
        self.assertEqual(self.published(self.merge, 1, "failure"), (self.older, self.merge))
        self.github(self.merge, (self.merge, "success", True), (self.older, "success", True))
        self.assertEqual(self.published(self.merge, 2, "success"), (self.merge, self.merge))

    def test_the_root_takes_the_green_rerun_when_mains_newer_commit_has_no_web_build(self) -> None:
        self.github(self.newest, (self.newest, "success", False), (self.merge, "success", True),
                    (self.older, "success", True))
        self.assertEqual(self.published(self.merge, 2, "success"), (self.merge, self.newest))

    def test_a_green_rerun_of_an_older_merge_never_takes_the_root_back(self) -> None:
        self.github(self.newest, (self.newest, "success", True), (self.merge, "success", True),
                    (self.older, "success", True))
        self.assertEqual(self.published(self.merge, 3, "success"), (self.newest, self.newest))

    def test_green_runs_behind_mains_head_move_the_root_forward_only(self) -> None:
        green = [(sha, "success", True) for sha in (self.newest, self.merge, self.older)]
        head = self.commit("head")
        self.github(head, (head, "failure", False), *green[2:])
        self.assertEqual(self.published(self.older, 1, "success"), (self.older, head))
        self.github(head, (head, "failure", False), *green[1:])
        self.assertEqual(self.published(self.merge, 1, "success"), (self.merge, head))
        self.assertIsNone(self.published(self.older, 1, "success"))
        self.assertIsNone(self.published(self.merge, 1, "success"))
        self.github(head, (head, "failure", False), *green)
        self.assertEqual(self.published(self.newest, 1, "success"), (self.newest, head))

    def test_an_older_run_that_passed_the_gate_publishes_the_newer_build_when_it_comes_last(self) -> None:
        head = self.commit("head")
        self.github(head, (head, "failure", False), (self.newest, "success", True),
                    (self.merge, "success", True), (self.older, "success", True))
        self.assertEqual([self.gate(self.completed(sha, 1, "success"))
                          for sha in (self.newest, self.merge)], ["true", "true"])
        for sha in (self.newest, self.merge):
            self.assertEqual(self.build(self.completed(sha, 1, "success")), (self.newest, head))

    def test_a_green_run_publishes_when_the_sites_commit_cannot_be_read_or_is_not_in_main(self) -> None:
        self.git("checkout", "--quiet", "--detach", self.merge)
        aside = self.commit("aside")
        self.github(self.newest, (self.newest, "failure", False), (self.merge, "success", True))
        link = 'main at \\x3ca href="https://github.com/owner/lab/commit/{}">'
        pages = {"no answer": None, "no stamp": "<html>a version</html>",
                 "unknown commit": link.format("0" * 40), "outside main": link.format(aside)}
        for name, page in pages.items():
            with self.subTest(name):
                self.server.page = page
                self.assertEqual(self.published(self.merge, 1, "success"), (self.merge, self.newest))

    def test_in_any_order_of_completion_the_root_never_goes_back_and_ends_on_the_newest_green_build(self) -> None:
        head = self.commit("head")
        history = [self.older, self.merge, self.newest]
        for order in itertools.permutations(history):
            with self.subTest(order=[history.index(sha) for sha in order]):
                self.server.page = None
                root = -1
                for count, sha in enumerate(order, start=1):
                    green = sorted(order[:count], key=history.index, reverse=True)
                    self.github(head, *((commit, "success", True) for commit in green))
                    shown = self.published(sha, 1, "success")
                    if shown:
                        self.assertGreaterEqual(history.index(shown[0]), root)
                        root = history.index(shown[0])
                    self.assertEqual(root, history.index(green[0]))

    def test_a_green_run_without_a_web_build_moves_the_progress_page_and_leaves_the_root(self) -> None:
        head = self.commit("head")
        self.github(self.merge, (self.merge, "success", True))
        self.assertEqual(self.published(self.merge, 1, "success"), (self.merge, self.merge))
        self.github(head, (self.newest, "success", False), (self.merge, "success", True))
        self.assertEqual(self.published(self.newest, 1, "success"), (self.merge, head))

    def test_a_run_that_publishes_without_the_sites_commit_says_so_in_one_warning(self) -> None:
        self.git("checkout", "--quiet", "--detach", self.merge)
        aside = self.commit("aside")
        self.github(self.newest, (self.merge, "success", True))
        working = self.state.read_text(encoding="utf-8")
        broken = json.dumps({**json.loads(working), "compare": "down"})
        link = 'main at \\x3ca href="https://github.com/owner/lab/commit/{}">'
        covered = link.format(self.merge)
        cases = {"no answer": (None, False, working),
                 "an answer cut off after the stamp": (covered, True, working),
                 "no stamp": ("<html>a version</html>", False, working),
                 "a commit outside main": (link.format(aside), False, working),
                 "no comparison": (covered, False, broken)}
        run = self.completed(self.merge, 1, "success")
        for name, (page, cut_off, github) in cases.items():
            with self.subTest(name):
                self.server.page, self.server.cut_off = page, cut_off
                self.state.write_text(github, encoding="utf-8")
                self.assertEqual(self.gate(run), "true")
                lines = self.printed.splitlines()
                self.assertEqual(len(lines), 2, self.printed)
                self.assertTrue(lines[0].startswith("::warning "), self.printed)
                self.assertIn(self.merge[:7], lines[0])
        self.server.page, self.server.cut_off = covered, False
        self.state.write_text(working, encoding="utf-8")
        self.assertEqual(self.gate(run), "false")
        self.assertNotIn("::warning", self.printed)

    def test_no_rerun_that_ends_in_anything_but_success_publishes(self) -> None:
        self.github(self.merge, (self.merge, "failure", True), (self.older, "success", True))
        for conclusion in ("failure", "cancelled", "timed_out", "startup_failure",
                           "action_required", "neutral", "skipped", "stale"):
            with self.subTest(conclusion=conclusion):
                self.assertEqual(self.gate(self.completed(self.merge, 2, conclusion)), "false")


if __name__ == "__main__":
    unittest.main()
