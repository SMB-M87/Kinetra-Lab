from __future__ import annotations

import json
import sys
import unittest
from pathlib import Path

VOICES = Path(__file__).resolve().parents[1] / "voices"
sys.dont_write_bytecode = True
sys.path.insert(0, str(VOICES))

import benchmark  # noqa: E402
import stress  # noqa: E402

try:
    import numpy as np
    from delivery import delivery
except ImportError:
    np = None

PAGE = """# A page

## The script

The times are those of the film.

**0:00. A meadow.**

> It has *one* life.
>
> *(1 s)*
>
> Let's just
> stay with it.

**0:14. It walks.**

> Not in the test.

**1:30. It is gone.**

> One child.
>
> *(2.5 s)*
>
> What now?

**Black.**

## What to judge

> Not the script.
"""


class BenchmarkTests(unittest.TestCase):
    def test_the_script_is_its_quotes_with_the_silence_after_each(self):
        lines = benchmark.script_lines(PAGE)
        self.assertEqual([line.text for line in lines],
                         ["It has *one* life.", "Let's just stay with it.", "Not in the test.", "One child.", "What now?"])
        self.assertEqual([line.pause for line in lines],
                         [1.0, benchmark.AFTER_A_LINE, benchmark.AFTER_A_LINE, 2.5, benchmark.AFTER_A_LINE])

    def test_the_voice_test_is_the_opening_and_the_end(self):
        lines = benchmark.voice_test(PAGE)
        self.assertEqual([(line.text, line.pause) for line in lines],
                         [("It has *one* life.", 1.0), ("Let's just stay with it.", benchmark.BETWEEN_PASSAGES),
                          ("One child.", 2.5), ("What now?", 0.0)])

    def test_a_script_without_a_passage_names_what_is_missing(self):
        with self.assertRaisesRegex(benchmark.BenchmarkError, "One child"):
            benchmark.voice_test(PAGE.replace("One child.", "Two children."))
        with self.assertRaisesRegex(benchmark.BenchmarkError, "stay with it"):
            benchmark.voice_test(PAGE.replace("stay with it.", "watch."))
        with self.assertRaisesRegex(benchmark.BenchmarkError, "The script"):
            benchmark.voice_test("# Nothing here\n")


class StressTests(unittest.TestCase):
    SOUNDS = {"for": "fɚ", "a": "ɐ", "fire": "fˈaɪɚ", "never": "nˈɛvɚ", "its": "ɪts", "under": "ˌʌndɚ"}

    def phonemize(self, text: str) -> str:
        return " ".join(self.SOUNDS[word] for word in text.split()).replace("fɚ ɐ", "fɚɹə")

    def test_a_plus_raises_a_word_and_a_minus_lowers_it(self):
        self.assertEqual(stress.stressed("+its -fire", self.phonemize), "ˈɪts fˌaɪɚ")
        self.assertEqual(stress.stressed("+under +fire", self.phonemize), "ˈʌndɚ fˈaɪɚ")

    def test_a_text_without_marks_is_spoken_as_it_is(self):
        self.assertEqual(stress.stressed("for a fire", self.phonemize), "fɚɹə fˈaɪɚ")

    def test_a_mark_finds_its_word_after_two_that_run_together(self):
        self.assertEqual(stress.stressed("for a fire -never", self.phonemize), "fɚɹə fˈaɪɚ nˌɛvɚ")

    def test_a_word_that_runs_together_with_its_neighbour_cannot_be_stressed(self):
        with self.assertRaisesRegex(stress.StressError, "'a' in 'for \\+a fire'"):
            stress.stressed("for +a fire", self.phonemize)


class CandidateTests(unittest.TestCase):
    def test_every_candidate_has_a_letter_of_its_own_and_a_shape_of_whole_lines(self):
        candidates = json.loads((VOICES / "candidates.json").read_text(encoding="utf-8"))["candidates"]
        labels = sorted(candidate["label"] for candidate in candidates)
        self.assertEqual(labels, [chr(ord("A") + index) for index in range(len(candidates))])
        for candidate in candidates:
            for text, segments in candidate["settings"].get("lines", {}).items():
                said = " ".join(segment["say"] for segment in segments)
                plain = [word.lstrip("+-").strip(",") for word in said.split()]
                self.assertEqual(plain, [word.strip(",") for word in text.split()], text)

    def test_the_page_takes_its_data_in_one_place_and_names_no_service(self):
        page = (VOICES / "page.html").read_text(encoding="utf-8")
        self.assertEqual(page.count("/*DATA*/null"), 1)
        self.assertNotRegex(page.lower(), "kokoro|eleven")


@unittest.skipUnless(np, "the measurements need numpy")
class DeliveryTests(unittest.TestCase):
    RATE = 24000

    def tone(self, start: float, end: float, seconds: float):
        hertz = np.geomspace(start, end, int(seconds * self.RATE))
        return (0.3 * np.sign(np.sin(2 * np.pi * np.cumsum(hertz) / self.RATE))).astype(np.float32)

    def test_a_steady_tone_has_its_pitch_and_no_range(self):
        measured = delivery([self.tone(200, 200, 1)], ["one two three"], self.RATE)
        self.assertEqual((measured["pitch"], measured["pitch_range"], measured["words_per_second"]), (200, 0.0, 3.0))

    def test_a_falling_octave_has_its_range_and_a_low_end(self):
        measured = delivery([self.tone(300, 150, 1)], ["one"], self.RATE)
        self.assertAlmostEqual(measured["pitch_range"], 10.8, delta=0.5)
        self.assertLess(measured["line_end"], -4)

    def test_a_silence_inside_a_line_is_not_speech(self):
        line = np.concatenate([self.tone(200, 200, 1), np.zeros(self.RATE, np.float32), self.tone(200, 200, 1)])
        measured = delivery([line], ["one two three four"], self.RATE)
        self.assertAlmostEqual(measured["silence"], 1.0, delta=0.05)
        self.assertAlmostEqual(measured["words_per_second"], 2.0, delta=0.1)


if __name__ == "__main__":
    unittest.main()
