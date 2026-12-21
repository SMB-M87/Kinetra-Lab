from __future__ import annotations

import contextlib
import io
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "logic_io"))

import check_logic_io as cl  # noqa: E402


def rules(line: str) -> list[str]:
    return [hit.rule for hit in cl.scan_text("labs/x/src/a.cpp", line + "\n")]


def run(root: Path, *arguments: str) -> tuple[int, str]:
    out = io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
        status = cl.main(["--root", str(root), *arguments])
    return status, out.getvalue()


def write(root: Path, path: str, text: str) -> None:
    target = root / path
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(text, encoding="utf-8")


def lab(root: Path, logic: str, extra: dict[str, str] | None = None) -> None:
    write(root, "labs/toy/CMakeLists.txt",
          "add_library(kinetra_toy_logic src/world.cpp\n    src/rules.cpp)\n"
          "add_library(kinetra_toy_presentation src/view.cpp)\n"
          "add_executable(kinetra_toy src/main.cpp)\n")
    write(root, "labs/toy/include/toy/world.h", "#pragma once\nnamespace toy { int size(); }\n")
    write(root, "labs/toy/src/world.cpp", '#include "toy/world.h"\n' + logic)
    write(root, "labs/toy/src/rules.cpp", "int rules() { return 1; }\n")
    write(root, "labs/toy/src/view.cpp", "#include <fstream>\nstd::ofstream view;\n")
    write(root, "labs/toy/src/main.cpp", "#include <fstream>\nint main() { std::ofstream out(\"x\"); }\n")
    for path, text in (extra or {}).items():
        write(root, path, text)


class RuleTests(unittest.TestCase):
    def test_each_rule_finds_its_pattern(self):
        cases = {
            "#include <fstream>": ["stream"],
            "std::ofstream out(path, std::ios::binary);": ["stream"],
            "std::ifstream in(path);": ["stream"],
            "std::fstream both;": ["stream"],
            "std::basic_ofstream<char> wide;": ["stream"],
            "FILE *file = std::fopen(name, \"wb\");": ["c_file"],
            "fprintf(file, \"%d\", n);": ["c_file"],
            "_wfopen(name, L\"rb\");": ["c_file"],
            "std::filesystem::create_directories(directory);": ["fs_write"],
            "fs::remove_all(folder);": ["fs_write"],
            "std::filesystem::rename(from, to, error);": ["fs_write"],
            "fs::copy_file(a, b);": ["fs_write"],
        }
        for line, expected in cases.items():
            with self.subTest(line=line):
                self.assertEqual(rules(line), expected)

    def test_reading_names_and_text_is_no_file_access(self):
        for line in (
            "std::ostringstream text;",
            "std::istringstream in(text);",
            "auto name = path.filename();",
            "bool there = std::filesystem::exists(path);",
            "for (const auto &entry : std::filesystem::directory_iterator(directory))",
            "std::snprintf(buffer, size, \"%d\", n);",
            "world.remove(id);",
            "sink.flush();",
            "// std::ofstream in a comment",
            "const char *hint = \"std::ofstream out\";",
        ):
            with self.subTest(line=line):
                self.assertEqual(rules(line), [])


class TargetTests(unittest.TestCase):
    def test_only_logic_targets_and_their_lab_headers_are_scanned(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            lab(root, "int toy::size() { return 3; }\n")
            files = [p.relative_to(root.resolve()).as_posix() for p in cl.logic_files(root)]
            self.assertEqual(files, ["labs/toy/include/toy/world.h", "labs/toy/src/rules.cpp",
                                     "labs/toy/src/world.cpp"])
            self.assertEqual(run(root)[0], 0)

    def test_a_header_included_by_logic_is_scanned(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            lab(root, "int toy::size() { return 3; }\n",
                {"labs/toy/include/toy/world.h": "#pragma once\n#include \"toy/files.h\"\n",
                 "labs/toy/include/toy/files.h": "#pragma once\n#include <fstream>\n"})
            status, out = run(root)
            self.assertEqual(status, 1)
            self.assertIn("labs/toy/include/toy/files.h: 1 `stream` line(s) in logic", out)


class AllowlistTests(unittest.TestCase):
    def test_new_file_access_in_logic_fails_with_its_line(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            lab(root, "#include <fstream>\nvoid save() { std::ofstream out(\"x\"); }\n")
            status, out = run(root)
            self.assertEqual(status, 1)
            self.assertIn("labs/toy/src/world.cpp: 2 `stream` line(s) in logic, the allowlist has 0", out)
            self.assertIn("labs/toy/src/world.cpp:3: void save() { std::ofstream out(\"x\"); }", out)

    def test_an_allowlisted_count_passes_and_a_stale_one_fails(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            lab(root, "#include <fstream>\nvoid load() { std::ifstream in(\"x\"); }\n")
            write(root, str(cl.ALLOWLIST), "labs/toy/src/world.cpp stream 2 reads a bundled file\n")
            self.assertEqual(run(root)[0], 0)
            write(root, str(cl.ALLOWLIST), "labs/toy/src/world.cpp stream 3 reads a bundled file\n")
            status, out = run(root)
            self.assertEqual(status, 1)
            self.assertIn("has 2 `stream` line(s), not 3: lower its count to 2", out)

    def test_every_line_needs_a_known_rule_a_count_and_a_reason(self):
        entries, errors = cl.parse_allowlist(
            "labs/a.cpp stream 1\nlabs/b.cpp disk 1 why\nlabs/c.cpp stream x why\n"
            "labs/d.cpp stream 1 why\nlabs/d.cpp stream 2 again\n# a comment\n")
        self.assertEqual([e.path for e in entries], ["labs/d.cpp"])
        self.assertEqual(len(errors), 4)

    def test_the_allowlist_only_shrinks_against_the_base(self):
        base = cl.parse_allowlist("labs/a.cpp stream 2 why\n")[0]
        self.assertEqual(cl.compare_with_base(cl.parse_allowlist("labs/a.cpp stream 1 why\n")[0], base, "b"), [])
        self.assertEqual(len(cl.compare_with_base(cl.parse_allowlist("labs/a.cpp stream 3 why\n")[0], base, "b")), 1)
        self.assertEqual(len(cl.compare_with_base(cl.parse_allowlist("labs/b.cpp fs_write 1 why\n")[0], base, "b")), 1)

    def test_base_from_git(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            lab(root, "#include <fstream>\nvoid load() { std::ifstream in(\"x\"); }\n")
            write(root, str(cl.ALLOWLIST), "labs/toy/src/world.cpp stream 2 reads a bundled file\n")
            git = ["git", "-C", str(root), "-c", "user.name=t", "-c", "user.email=t@example.com"]
            subprocess.run([*git, "init", "-q"], check=True)
            subprocess.run([*git, "add", "-A"], check=True)
            subprocess.run([*git, "commit", "-q", "-m", "base"], check=True)
            self.assertEqual(run(root, "--base", "HEAD")[0], 0)
            write(root, "labs/toy/src/rules.cpp", "#include <fstream>\n")
            write(root, str(cl.ALLOWLIST), "labs/toy/src/world.cpp stream 2 reads a bundled file\n"
                                           "labs/toy/src/rules.cpp stream 1 a new reader\n")
            status, out = run(root, "--base", "HEAD")
            self.assertEqual(status, 1)
            self.assertIn("The allowlist only shrinks", out)
            self.assertEqual(run(root, "--base", "no-such-ref")[0], 2)


class EvasionTests(unittest.TestCase):
    def test_file_access_under_another_spelling_is_found(self):
        for text in (
            "namespace stdfs = std::filesystem;\nvoid f() { stdfs::remove(\"x\"); }",
            "namespace files = std::filesystem;\nvoid f() { files::create_directories(\"x\"); }",
            "void f() { std::rename(\"a.json\", \"b.json\"); }",
            "void f() { std::filebuf buffer; buffer.open(\"x\", std::ios::out); }",
            "void f() { std::wofstream out(\"x\"); }",
            "void f() { std::wifstream in(\"x\"); }",
            "void f() { ::fopen(\"a\", \"w\"); }",
            "void f() { ::rename(\"a\", \"b\"); }",
        ):
            with self.subTest(text=text):
                self.assertTrue(cl.scan_text("labs/x/src/a.cpp", text + "\n"))

    def test_a_lab_header_included_in_angle_brackets_is_scanned(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            lab(root, "#include <toy/files.h>\nint toy::size() { return 3; }\n",
                {"labs/toy/include/toy/files.h": "#pragma once\n#include <fstream>\n"})
            status, out = run(root)
            self.assertEqual(status, 1)
            self.assertIn("labs/toy/include/toy/files.h: 1 `stream` line(s) in logic", out)

    def test_a_source_added_to_a_logic_target_later_is_scanned(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            lab(root, "int toy::size() { return 3; }\n",
                {"labs/toy/src/save.cpp": "#include <fstream>\nvoid save() { std::ofstream out(\"x\"); }\n"})
            cmake = root / "labs/toy/CMakeLists.txt"
            cmake.write_text(cmake.read_text(encoding="utf-8") +
                             "target_sources(kinetra_toy_logic PRIVATE src/save.cpp)\n", encoding="utf-8")
            status, out = run(root)
            self.assertEqual(status, 1)
            self.assertIn("labs/toy/src/save.cpp: 2 `stream` line(s) in logic", out)

    def test_a_member_or_a_qualified_name_like_a_c_file_function_is_no_file_access(self):
        for text in ("void f() { log.fopen(\"x\"); }", "void f() { journal::rename(\"a\", \"b\"); }",
                     "void f() { p->fwrite(\"x\"); }"):
            with self.subTest(text=text):
                self.assertEqual(cl.scan_text("labs/x/src/a.cpp", text + "\n"), [])

    def test_a_logic_source_that_is_quoted_is_read_and_one_that_is_missing_fails(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            lab(root, "int toy::size() { return 3; }\n",
                {"labs/toy/src/save.cpp": "#include <fstream>\n"})
            cmake = root / "labs/toy/CMakeLists.txt"
            cmake.write_text(cmake.read_text(encoding="utf-8") +
                             'target_sources(kinetra_toy_logic PRIVATE "src/save.cpp")\n', encoding="utf-8")
            status, out = run(root)
            self.assertEqual(status, 1)
            self.assertIn("labs/toy/src/save.cpp: 1 `stream` line(s) in logic", out)
            cmake.write_text(cmake.read_text(encoding="utf-8").replace('"src/save.cpp"', "src/gone.cpp"),
                             encoding="utf-8")
            status, out = run(root)
            self.assertEqual(status, 1)
            self.assertIn("kinetra_toy_logic names `src/gone.cpp`, which is no file", out)

    def test_a_reason_keeps_a_hash_and_only_a_whole_line_is_a_comment(self):
        entries, errors = cl.parse_allowlist("# a comment\nlabs/x/src/a.cpp stream 2 waits for #492\n", "allowlist")
        self.assertEqual(errors, [])
        self.assertEqual(entries[0].reason, "waits for #492")

    def test_a_count_in_other_digits_is_refused(self):
        entries, errors = cl.parse_allowlist("labs/x/src/a.cpp stream \u00b2 a reason\n", "allowlist")
        self.assertEqual(entries, [])
        self.assertIn("is not a positive number", errors[0])

    def test_a_using_directive_for_the_file_system_is_file_access(self):
        hits = cl.scan_text("labs/x/src/a.cpp", "using namespace std::filesystem;\nvoid f() { remove(\"x\"); }\n")
        self.assertEqual([(hit.line, hit.rule) for hit in hits], [(1, "fs_write")])

    def test_a_source_list_the_check_cannot_read_fails_and_generated_sources_are_skipped(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            lab(root, "int toy::size() { return 3; }\n")
            cmake = root / "labs/toy/CMakeLists.txt"
            cmake.write_text(cmake.read_text(encoding="utf-8") +
                             "target_sources(kinetra_toy_logic PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/texts.cpp)\n",
                             encoding="utf-8")
            self.assertEqual(run(root)[0], 0)
            cmake.write_text(cmake.read_text(encoding="utf-8") +
                             "target_sources(kinetra_toy_logic PRIVATE ${TOY_SOURCES})\n", encoding="utf-8")
            status, out = run(root)
            self.assertEqual(status, 1)
            self.assertIn("kinetra_toy_logic names `${TOY_SOURCES}`, which the check cannot read", out)


class RepositoryTests(unittest.TestCase):
    def test_this_repository_is_clean(self):
        self.assertEqual(run(ROOT)[0], 0)


if __name__ == "__main__":
    unittest.main()
