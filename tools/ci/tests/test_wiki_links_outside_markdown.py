from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parents[3]
TOOLS = ROOT / "external" / "Kinetra" / "tools"
NEEDS_ENGINE = unittest.skipUnless((TOOLS / "check_docs.py").is_file(), "external/Kinetra is not checked out")
LAB_WIKI = "https://github.com/SMB-M87/Kinetra-Lab/wiki/"
URL = re.compile(re.escape(LAB_WIKI) + r"[^\s)\"'<>`\]]+")
TEMPLATED = re.compile(r"\}/wiki/([A-Za-z0-9_\-]+(?:#[A-Za-z0-9_\-]+)?)")


def tracked_files_outside_markdown() -> list[Path]:
    listed = subprocess.run(["git", "-C", str(ROOT), "ls-files"], capture_output=True, text=True, check=True)
    return [ROOT / name for name in listed.stdout.splitlines()
            if not name.endswith(".md") and not name.startswith("external/")]


def lab_wiki_links() -> list[tuple[str, str]]:
    found = []
    for path in tracked_files_outside_markdown():
        try:
            text = path.read_text(encoding="utf-8")
        except (UnicodeDecodeError, FileNotFoundError, IsADirectoryError):
            continue
        for match in URL.finditer(text):
            found.append((str(path.relative_to(ROOT)), match.group(0).rstrip(".,;:")))
        for match in TEMPLATED.finditer(text):
            found.append((str(path.relative_to(ROOT)), LAB_WIKI + match.group(1)))
    return found


@NEEDS_ENGINE
class LabWikiLinksOutsideMarkdown(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        sys.path.insert(0, str(TOOLS))
        sys.dont_write_bytecode = True
        import check_docs

        cls.docs = check_docs

    def wiki(self, folder: Path) -> Path:
        tree = self.docs.docs_tree(ROOT, folder)
        if tree is None:
            if os.environ.get("KINETRA_WIKI_FETCH"):
                self.fail("no origin/wiki ref after the Documentation links step: push Lab's wiki branch to origin")
            self.skipTest("no origin/wiki ref (git fetch origin wiki:refs/remotes/origin/wiki)")
        return tree

    def problem(self, pages: dict[str, Path], url: str) -> str | None:
        named = self.docs.wiki_page_of(url, "https://github.com/SMB-M87/Kinetra-Lab/")
        if named is None:
            return None
        linked = pages.get(named[0].lower())
        if linked is None:
            return None if self.docs.record_page(named[0]) else f"no page {named[0]} on the wiki branch"
        if moved := self.docs.moved_problem(named, linked):
            return moved
        if named[1] and unquote(named[1]).lower() not in self.docs.anchors(linked):
            return f"no heading #{named[1]} in {named[0]}"
        return None

    def test_the_scan_finds_the_links_of_scripts_and_workflows(self) -> None:
        links = lab_wiki_links()
        self.assertIn(".github/workflows/after-ci.yml", {name for name, _ in links})
        self.assertIn(("tools/ci/windows_watch.py", LAB_WIKI + "Tools-ci"), links)
        self.assertTrue(any(name == "tools/ci/windows_watch.py" and "#continuous-integration" in url
                            for name, url in links), "the issue body's templated link to the Windows page")

    def test_every_lab_wiki_link_outside_markdown_names_a_live_page_and_heading(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            pages = self.docs.page_files(self.wiki(Path(folder)))
            problems = [f"{name}: {url}: {problem}" for name, url in lab_wiki_links()
                        if (problem := self.problem(pages, url))]
        self.assertEqual(problems, [])

    def test_a_link_to_a_moved_stub_or_a_missing_heading_is_a_problem(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            wiki = self.wiki(Path(folder))
            pages = self.docs.page_files(wiki)
            stubs = [path for path in pages.values() if path.parent.name == self.docs.MOVED]
            if not stubs:
                self.skipTest("the wiki branch has no moved/ stub")
            self.assertIsNotNone(self.problem(pages, LAB_WIKI + stubs[0].stem))
            live = next(path for path in pages.values() if path.parent.name != self.docs.MOVED)
            self.assertIsNotNone(self.problem(pages, LAB_WIKI + live.stem + "#no-such-heading-anywhere"))
            self.assertIsNone(self.problem(pages, LAB_WIKI + live.stem))


if __name__ == "__main__":
    unittest.main()
