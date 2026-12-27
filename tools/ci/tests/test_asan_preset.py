from __future__ import annotations

import json
import os
import re
import shlex
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SIZE = 4
PROBE = """
#include <array>
#include <climits>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

struct Row {
    std::array<int, 4> cells{};
    int next = 7;
};

int main(int, char** argv) {
    const std::string_view name = argv[1];
    const auto index = static_cast<std::size_t>(std::atoi(argv[2]));
    Row row;
    std::vector<int> list(4);
    list.reserve(8);
    const std::span<int> part(list.data(), 4);
    int* const heap = new int(1);
    int sum = INT_MAX - 3;
    if (name == "array write") row.cells[index] = 99;
    if (name == "array read") std::cout << row.cells[index];
    if (name == "vector write") list[index] = 99;
    if (name == "span write") part[index] = 99;
    if (name == "read after free" && index == 4) delete heap;
    if (name == "integer overflow") sum += static_cast<int>(index);
    std::cout << row.next << sum << *heap << list[0];
    delete heap;
}
"""
CONTAINERS = ("array write", "array read", "vector write", "span write")


def build_flags(command: str) -> tuple[str, ...]:
    words = shlex.split(command)
    for option in ("-o", "-c", "-isystem"):
        while option in words:
            at = words.index(option)
            del words[at:at + 2]
    return tuple(word for word in words if not re.match(r"-I|-D[A-Z]", word))


@unittest.skipIf(os.name == "nt", "the asan preset needs the sanitizers of Linux")
class AsanPreset(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        temporary = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temporary.cleanup)
        folder = Path(temporary.name)
        cls.done(["cmake", "--preset", "asan", "-B", str(folder),
                  "-DCMAKE_C_COMPILER_LAUNCHER=", "-DCMAKE_CXX_COMPILER_LAUNCHER="])
        entries = json.loads((folder / "compile_commands.json").read_text(encoding="utf-8"))
        cache = (folder / "CMakeCache.txt").read_text(encoding="utf-8").splitlines()
        link = next(line for line in cache if line.startswith("CMAKE_EXE_LINKER_FLAGS:")).split("=", 1)[1]
        source = folder / "probe.cpp"
        source.write_text(PROBE, encoding="utf-8")
        cls.probes = {}
        for flags in sorted({build_flags(e["command"]) for e in entries if e["file"].endswith(".cpp")}):
            program = folder / f"probe{len(cls.probes)}"
            cls.done([*flags, "-c", str(source), "-o", f"{program}.o"])
            cls.done([flags[0], f"{program}.o", *shlex.split(link), "-o", str(program)])
            cls.probes[" ".join(flags)] = program
        if not cls.probes:
            raise AssertionError("the asan preset compiles no C++ file")

    @classmethod
    def done(cls, words: list[str]) -> None:
        result = subprocess.run(words, cwd=ROOT, capture_output=True, text=True, check=False)
        if result.returncode != 0:
            raise AssertionError(f"{shlex.join(words)}\n{result.stderr}")

    def expect(self, names: tuple[str, ...], index: int, stops_with: str | None) -> None:
        for flags, program in self.probes.items():
            for name in names:
                with self.subTest(probe=name, flags=flags):
                    result = subprocess.run([str(program), name, str(index)],
                                            capture_output=True, text=True, check=False)
                    if stops_with is None:
                        self.assertEqual(result.returncode, 0, result.stderr)
                    else:
                        self.assertNotEqual(result.returncode, 0, result.stdout)
                        self.assertIn(stops_with, result.stderr)

    def test_an_index_one_past_the_end_of_a_container_stops_the_program(self) -> None:
        self.expect(CONTAINERS, SIZE, "Assertion")

    def test_the_first_and_last_index_run_on(self) -> None:
        for index in (0, SIZE - 1):
            self.expect((*CONTAINERS, "read after free", "integer overflow"), index, None)

    def test_a_read_of_freed_memory_still_stops_the_program(self) -> None:
        self.expect(("read after free",), SIZE, "heap-use-after-free")

    def test_undefined_behavior_still_stops_the_program(self) -> None:
        self.expect(("integer overflow",), SIZE, "signed integer overflow")


if __name__ == "__main__":
    unittest.main()
