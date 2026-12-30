from __future__ import annotations

import json
import re
import shutil
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

VOICES = Path(__file__).resolve().parents[1] / "voices"
sys.dont_write_bytecode = True
sys.path.insert(0, str(VOICES))
sys.path.insert(0, str(VOICES.parent))

import benchmark  # noqa: E402
import stress  # noqa: E402

try:
    import numpy as np
    from delivery import delivery
except ImportError:
    np = None

KOKORO = types.ModuleType("kokoro_onnx")
KOKORO.Kokoro = None
if np:
    with mock.patch.object(sys, "path", [*sys.path]):
        sys.modules["kokoro_onnx"] = KOKORO
        import compare
        import kokoro_voice
        import speech
        del sys.modules["kokoro_onnx"]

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

    def test_a_dash_on_its_own_is_text_and_not_a_mark(self):
        sounds = {**self.SOUNDS, "-": "—"}
        self.assertEqual(stress.stressed("fire - -never", lambda text: " ".join(map(sounds.get, text.split()))),
                         "fˈaɪɚ — nˌɛvɚ")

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

    def test_a_line_without_a_voiced_sound_leaves_the_line_end_of_the_others(self):
        spoken, silent = self.tone(300, 150, 1), np.zeros(self.RATE, np.float32)
        silent[::500] = 0.01
        self.assertEqual(delivery([spoken, silent], ["one", "two"], self.RATE)["line_end"],
                         delivery([spoken], ["one"], self.RATE)["line_end"])

    def test_a_silence_inside_a_line_is_not_speech(self):
        line = np.concatenate([self.tone(200, 200, 1), np.zeros(self.RATE, np.float32), self.tone(200, 200, 1)])
        measured = delivery([line], ["one two three four"], self.RATE)
        self.assertAlmostEqual(measured["silence"], 1.0, delta=0.05)
        self.assertAlmostEqual(measured["words_per_second"], 2.0, delta=0.1)

    def test_a_low_and_a_high_voice_each_have_their_own_pitch(self):
        for hertz in (80, 120, 330):
            with self.subTest(hertz=hertz):
                measured = delivery([self.tone(hertz, hertz, 1)], ["one"], self.RATE)
                self.assertAlmostEqual(measured["pitch"], hertz, delta=0.02 * hertz)


class FakeKokoro:
    RATE = 1000
    ROWS = 4
    STYLES = {"af_one": 1.0, "bm_two": 3.0}

    def __init__(self, *_):
        self.spoken = []
        self.tokenizer = types.SimpleNamespace(phonemize=lambda text, _: " ".join(f"<{word}>" for word in text.split()))

    def get_voices(self):
        return list(self.STYLES)

    def get_voice_style(self, name):
        rows = np.arange(self.ROWS, dtype=np.float32)[:, None, None]
        return np.full((self.ROWS, 1, 256), self.STYLES[name], np.float32) + 10 * rows

    def create(self, text, voice, speed, lang, is_phonemes=False):
        style = self.get_voice_style(voice) if isinstance(voice, str) else voice
        self.spoken.append((text if is_phonemes else self.tokenizer.phonemize(text, lang), speed, style))
        return np.full(100, 0.5, np.float32), self.RATE


@unittest.skipUnless(np, "the voices need numpy")
class KokoroVoiceTests(unittest.TestCase):
    def setUp(self):
        with mock.patch.object(kokoro_voice, "Kokoro", FakeKokoro):
            self.voice = kokoro_voice.KokoroVoice(Path("model"))

    def spoken(self):
        return [(text, speed) for text, speed, _ in self.voice.kokoro.spoken]

    def style(self, **settings):
        self.voice.speak("One.", dict(voices={"af_one": 1.0}, **settings))
        return self.voice.kokoro.spoken[-1][2]

    def test_a_voice_without_tuning_speaks_as_the_films_do(self):
        module = types.ModuleType("kokoro_onnx")
        film = FakeKokoro()
        module.Kokoro = lambda *_: film
        with tempfile.NamedTemporaryFile() as model, mock.patch.dict(sys.modules, kokoro_onnx=module):
            synthesize = speech.kokoro_synthesizer(Path(model.name), Path(model.name), "af_one")
            for text in ("One child. One piece of wood.", "This is Kinetra's world."):
                synthesize(text, 1.0)
                self.voice.speak(text, dict(voices={"af_one": 1.0}, speed=1.0))
        self.assertEqual(self.spoken(), [(text, speed) for text, speed, _ in film.spoken])
        for ours, theirs in zip(self.voice.kokoro.spoken, film.spoken):
            np.testing.assert_array_equal(ours[2], theirs[2])

    def test_a_shaped_line_has_a_speed_and_a_silence_per_part(self):
        parts = [dict(say="I know.", pause=0.25), dict(say="I wrote it.", speed=0.5)]
        samples, rate = self.voice.speak("I know. I wrote it.", dict(voices={"af_one": 1.0}, speed=0.9,
                                                                    lines={"I know. I wrote it.": parts}))
        self.assertEqual(self.spoken(), [("<I> <know.>", 0.9), ("<I> <wrote> <it.>", 0.5)])
        np.testing.assert_array_equal(samples != 0, [True] * 100 + [False] * 250 + [True] * 100)
        self.assertEqual(rate, FakeKokoro.RATE)

    def test_by_sentence_speaks_each_sentence_with_a_silence_between_them(self):
        samples, _ = self.voice.speak("Is it 0.5 there? I don't know. No end",
                                      dict(voices={"af_one": 1.0}, by_sentence=True, sentence_pause=0.1))
        self.assertEqual([text for text, _ in self.spoken()],
                         ["<Is> <it> <0.5> <there?>", "<I> <don't> <know.>", "<No> <end>"])
        self.assertEqual(len(samples), 3 * 100 + 2 * 100)

    def test_a_stress_mark_on_kinetras_name_is_heard_as_stress_and_not_as_a_word(self):
        for marked, sounds in (("I am +Kinetra.", "<I> <am> kinˈeːtɹɑ<.>"), ("+Kinetra lives.", "kinˈeːtɹɑ <lives.>"),
                               ("-Kinetra lives.", "kinˌeːtɹɑ <lives.>")):
            with self.subTest(marked=marked):
                self.assertEqual(self.voice.phonemes(marked), sounds)

    def test_a_style_row_is_the_style_of_every_length(self):
        for row in range(FakeKokoro.ROWS):
            with self.subTest(row=row):
                np.testing.assert_array_equal(self.style(style_row=row), np.full((FakeKokoro.ROWS, 1, 256), 1 + 10 * row))

    def test_expression_widens_the_melody_and_leaves_the_timbre(self):
        plain, strong = self.style(), self.style(expression=2.0)
        np.testing.assert_array_equal(strong[..., :128], plain[..., :128])
        np.testing.assert_allclose(strong[..., 128:], plain[..., 128:] - 1.0)


@unittest.skipUnless(np, "the comparison needs numpy")
class CompareTests(unittest.TestCase):
    RATE = 24000

    def test_every_line_has_its_time_in_the_track_and_its_silence_after_it(self):
        spoken = [np.full(100, 0.1, np.float32), np.full(300, 0.2, np.float32)]
        track, times = compare.assemble(spoken, [benchmark.Line("One.", 0.5), benchmark.Line("Two.", 0.0)], 1000)
        self.assertEqual(times, [[0.0, 0.1], [0.6, 0.9]])
        np.testing.assert_array_equal(track, np.concatenate([spoken[0], np.zeros(500, np.float32), spoken[1]]))

    def test_the_page_holds_the_lines_as_data_whatever_they_say(self):
        lines = [benchmark.Line('A "quote" and </script><b>', 0.0)]
        voices = [dict(label="A", seconds=1.0, times=[[0, 1]], bars=[100], audio="")]
        with tempfile.TemporaryDirectory() as folder:
            target = Path(folder) / "index.html"
            compare.write_page(target, lines, voices)
            page = target.read_text(encoding="utf-8")
        self.assertEqual(page.count("</script>"), 1)
        data = json.loads(re.search(r"^const data = (.*);$", page, re.MULTILINE)[1])
        self.assertEqual(data, dict(lines=[lines[0].text], voices=voices))

    @unittest.skipUnless(shutil.which("ffmpeg"), "the loudness needs ffmpeg")
    def test_a_soft_and_a_loud_voice_become_equally_loud_and_keep_their_times(self):
        time = np.arange(2 * self.RATE) / self.RATE
        voice = np.sin(2 * np.pi * 220 * time) * np.where(time % 0.5 < 0.02, 1.0, 0.1)
        for level in (0.02, 0.9):
            with self.subTest(level=level):
                result = compare.equally_loud("voice", (level * voice).astype(np.float32), self.RATE)
                self.assertAlmostEqual(compare.loudness(result, self.RATE), -16.0, delta=0.2)
                self.assertLessEqual(np.abs(result).max(), 10 ** (-1.5 / 20) + 1e-3)
                self.assertEqual(len(result), len(voice))
                self.assertLessEqual(abs(int(np.argmax(np.abs(result) > 0.3)) - int(np.argmax(voice > 0.3))), 24)

    def test_a_loudness_reached_in_the_last_round_counts_and_one_never_reached_stops(self):
        soft, made = np.full(4, 0.1, np.float32), np.full(4, 0.4, np.float32)
        limited = types.SimpleNamespace(stdout=made.astype("<f4").tobytes())
        for last, reached in ((-16.1, True), (-15.7, False)):
            measured = [-30.0] + [-18.0] * (compare.ROUNDS - 1) + [last]
            with self.subTest(last=last), mock.patch.object(compare, "filtered", return_value=limited), \
                    mock.patch.object(compare, "loudness", side_effect=measured):
                if reached:
                    np.testing.assert_array_equal(compare.equally_loud("voice", soft, self.RATE), made)
                else:
                    with self.assertRaisesRegex(SystemExit, "voice stays at -15.7 LUFS"):
                        compare.equally_loud("voice", soft, self.RATE)


if __name__ == "__main__":
    unittest.main()
