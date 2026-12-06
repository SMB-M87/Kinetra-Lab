"""Tests of tools/capture/tour_text.py and tools/capture/tour_voice.py.

Run: python3 -B -m unittest discover -s tools/capture/tests -v   (CTest: kinetra_capture_tour_tools)
The voice is a stand-in that returns a tone as long as the text, so no model is needed.
"""

from __future__ import annotations

import contextlib
import io
import json
import sys
import tempfile
import unittest
import wave
from array import array
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
# No __pycache__ next to the tools, where it would show up as an untracked changed path.
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "capture"))

import tour_text  # noqa: E402
import tour_voice  # noqa: E402

RATE = 1000
# The stand-in voice speaks this many characters a second at speed 1.
CHARACTERS_PER_SECOND = 10


def chapter(seconds: float, title: str, audience: str = "everyone", summary: str = "What it shows.") -> dict:
    return {"frame": round(seconds * 60), "seconds": seconds, "title": title, "audience": audience, "summary": summary}


def line(seconds: float, text: str, slot_seconds: float = 3.0) -> dict:
    return {"frame": round(seconds * 60), "seconds": seconds, "slot_seconds": slot_seconds, "text": text}


def transcript(chapters: list[dict] | None = None, lines: list[dict] | None = None, seconds: float = 60) -> dict:
    """A tour transcript of `seconds` at 60 frames a second; three chapters unless given."""
    if chapters is None:
        chapters = [chapter(0, "Opening"), chapter(20, "Demo: steering", "programmers"), chapter(40, "Where to find it")]
    return {"frames_per_second": 60, "frames": round(seconds * 60), "chapters": chapters, "lines": lines or []}


def write_transcript(directory: str, content: dict | str) -> Path:
    path = Path(directory) / "tour.json"
    path.write_text(content if isinstance(content, str) else json.dumps(content), encoding="utf-8")
    return path


class Voice:
    """A stand-in synthesizer: a tone of `value` as long as the text takes at its speed."""

    def __init__(self, rate: int = RATE):
        self.rate = rate
        self.calls: list[tuple[str, float]] = []

    def __call__(self, text: str, speed: float) -> tuple[array, int]:
        self.calls.append((text, speed))
        samples = round(len(text) / CHARACTERS_PER_SECOND / speed * self.rate)
        return array("h", [len(self.calls)] * samples), self.rate


def run(tool, arguments: list[str], **options) -> tuple[int, str, str]:
    """The exit status, standard output and standard error of `tool.main(arguments)`."""
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        status = tool.main(arguments, **options)
    return status, out.getvalue(), err.getvalue()


class TimestampTests(unittest.TestCase):
    def test_timestamps_round_down_and_add_hours_from_an_hour_on(self):
        self.assertEqual(tour_text.timestamp(0), "0:00")
        self.assertEqual(tour_text.timestamp(9.999), "0:09")
        self.assertEqual(tour_text.timestamp(75.9), "1:15")
        self.assertEqual(tour_text.timestamp(600), "10:00")
        self.assertEqual(tour_text.timestamp(3725), "1:02:05")


class LoadTests(unittest.TestCase):
    def load(self, content: dict | str) -> dict:
        with tempfile.TemporaryDirectory() as directory:
            return tour_text.load_transcript(write_transcript(directory, content))

    def test_a_transcript_loads_as_written(self):
        content = transcript(lines=[line(1, "Hello.")])
        self.assertEqual(self.load(content), content)

    def test_a_missing_file_and_text_that_is_no_json_are_rejected(self):
        with self.assertRaisesRegex(tour_text.TranscriptError, "cannot read the tour transcript"):
            tour_text.load_transcript(Path("/nonexistent/tour.json"))
        with self.assertRaisesRegex(tour_text.TranscriptError, "cannot read the tour transcript"):
            self.load("frames: 12")

    def test_missing_and_wrong_fields_are_rejected(self):
        for broken in (
            {"frames": 60, "chapters": [], "lines": []},
            dict(transcript(), frames=0),
            dict(transcript(), frames_per_second=59.94),
            transcript(chapters=[chapter(0, "")]),
            transcript(chapters=[chapter(0, "Opening", audience="children")]),
            transcript(chapters=[{"title": "Opening", "audience": "everyone", "summary": ""}]),
            transcript(lines=[line(1, "")]),
            transcript(lines=[line(1, "Hello.", slot_seconds=0)]),
            transcript(lines=[{"text": "Hello.", "slot_seconds": 2}]),
            [1, 2, 3],
        ):
            with self.subTest(broken=broken), self.assertRaises(tour_text.TranscriptError):
                self.load(json.dumps(broken))


class DescriptionTests(unittest.TestCase):
    def test_the_chapter_list_has_the_times_of_the_transcript_and_marks_chapters_for_programmers(self):
        text = tour_text.description(transcript(), None)
        self.assertIn("CHAPTERS\n0:00 Opening\n0:20 Demo: steering (for programmers)\n0:40 Where to find it\n", text)
        # The paragraph below the list names the chapter without the mark.
        self.assertIn("\nDemo: steering. What it shows.\n", text)
        self.assertIn("https://github.com/SMB-M87/Kinetra-Lab/releases", text)
        self.assertTrue(text.endswith("\n"))

    def test_the_version_is_named_when_given(self):
        self.assertIn("A full tour of Kinetra-Lab v0.1.0:", tour_text.description(transcript(), "v0.1.0"))
        self.assertIn("A full tour of Kinetra-Lab:", tour_text.description(transcript(), None))
        self.assertEqual(tour_text.title("v0.1.0"), "Kinetra-Lab v0.1.0: the full tour (Demo, Dotio, i4sim, Evo)")
        self.assertEqual(tour_text.title(None), "Kinetra-Lab: the full tour (Demo, Dotio, i4sim, Evo)")

    def test_chapters_that_would_not_show_as_a_list_are_rejected(self):
        cases = {
            "at least 3 chapters": transcript(chapters=[chapter(0, "Opening"), chapter(30, "Demo")]),
            "does not start at 0:00": transcript(chapters=[chapter(1, "Opening"), chapter(20, "Demo"), chapter(40, "End")]),
            '"Demo" is shorter than 10 seconds': transcript(
                chapters=[chapter(0, "Opening"), chapter(20, "Demo"), chapter(29.9, "End")]
            ),
            '"Where to find it" is shorter than 10 seconds': transcript(seconds=49),
        }
        for message, broken in cases.items():
            with self.subTest(message=message), self.assertRaisesRegex(tour_text.TranscriptError, message):
                tour_text.description(broken, None)

    def test_text_the_platform_refuses_is_rejected(self):
        bracket = transcript(chapters=[chapter(0, "Opening", summary="A -> B"), chapter(20, "Demo"), chapter(40, "End")])
        with self.assertRaisesRegex(tour_text.TranscriptError, "angle bracket"):
            tour_text.description(bracket, None)
        long = transcript(chapters=[chapter(0, "Opening", summary="x" * 5000), chapter(20, "Demo"), chapter(40, "End")])
        with self.assertRaisesRegex(tour_text.TranscriptError, "over the limit of 5000"):
            tour_text.description(long, None)
        with self.assertRaisesRegex(tour_text.TranscriptError, "over the limit of 100"):
            tour_text.title("v" + "1" * 80)


class TextToolTests(unittest.TestCase):
    def test_the_tool_prints_the_title_and_the_description(self):
        with tempfile.TemporaryDirectory() as directory:
            path = str(write_transcript(directory, transcript()))
            self.assertEqual(
                run(tour_text, ["title", path, "--version", "v0.1.0"]),
                (0, "Kinetra-Lab v0.1.0: the full tour (Demo, Dotio, i4sim, Evo)\n", ""),
            )
            status, out, err = run(tour_text, ["description", path])
            self.assertEqual((status, err), (0, ""))
            self.assertEqual(out, tour_text.description(transcript(), None))

    def test_the_tool_exits_1_with_the_reason_for_a_transcript_it_cannot_use(self):
        with tempfile.TemporaryDirectory() as directory:
            path = str(write_transcript(directory, transcript(seconds=45)))
            status, out, err = run(tour_text, ["description", path])
        self.assertEqual((status, out), (1, ""))
        self.assertRegex(err, r'^tour_text: chapter "Where to find it" is shorter than 10 seconds')


class PlacementTests(unittest.TestCase):
    def test_every_line_is_spoken_once_at_its_own_pace_when_it_fits(self):
        voice = Voice()
        tour = transcript(lines=[line(1, "Ten chars."), line(5, "Twenty characters..."), line(50, "The end.")])
        placements, rate = tour_voice.place_lines(tour, voice)
        self.assertEqual(rate, RATE)
        self.assertEqual(voice.calls, [("Ten chars.", 1.0), ("Twenty characters...", 1.0), ("The end.", 1.0)])
        self.assertEqual([p.start_seconds for p in placements], [1, 5, 50])
        self.assertEqual([p.seconds for p in placements], [1.0, 2.0, 0.8])
        # Until the next line, or the end of the video, less the silence kept between lines.
        self.assertEqual(
            [round(p.available_seconds, 3) for p in placements],
            [4 - tour_voice.BREATH_SECONDS, 45 - tour_voice.BREATH_SECONDS, 10 - tour_voice.BREATH_SECONDS],
        )

    def test_a_line_that_runs_over_is_spoken_again_just_fast_enough(self):
        voice = Voice()
        # 21 characters take 2.1 s; the next line leaves 2 s less the breath.
        tour = transcript(lines=[line(1, "Twenty-one characters"), line(3, "Next.")])
        placements, _ = tour_voice.place_lines(tour, voice)
        self.assertEqual(voice.calls[0], ("Twenty-one characters", 1.0))
        text, speed = voice.calls[1]
        self.assertEqual(text, "Twenty-one characters")
        self.assertGreater(speed, 1.0)
        self.assertLessEqual(speed, tour_voice.FASTEST_SPEED)
        self.assertEqual(placements[0].speed, speed)
        self.assertLessEqual(placements[0].seconds, placements[0].available_seconds)

    def test_a_line_that_cannot_fit_is_named(self):
        tour = transcript(lines=[line(1, "Far too many characters for one second."), line(2, "Next.")])
        with self.assertRaisesRegex(tour_voice.TranscriptError, r'the line at 1\.0 s takes .* "Far too many characters'):
            tour_voice.place_lines(tour, Voice())

    def test_a_voice_that_changes_its_sample_rate_is_rejected(self):
        rates = iter([RATE, 2 * RATE])

        def voice(text: str, speed: float) -> tuple[array, int]:
            rate = next(rates)
            return array("h", [1] * rate), rate

        with self.assertRaisesRegex(tour_voice.TranscriptError, "changed its sample rate from 1000 to 2000"):
            tour_voice.place_lines(transcript(lines=[line(1, "One."), line(5, "Two.")]), voice)


class TrackTests(unittest.TestCase):
    def test_the_track_is_as_long_as_the_video_with_each_line_at_its_second_and_silence_between(self):
        tour = transcript(lines=[line(1, "Ten chars."), line(5, "Twenty characters...")], seconds=10)
        placements, rate = tour_voice.place_lines(tour, Voice())
        track = tour_voice.mix(placements, rate, tour_text.duration_seconds(tour))
        self.assertEqual(len(track), 10 * RATE)
        self.assertEqual(set(track[:1000]), {0})
        self.assertEqual(set(track[1000:2000]), {1})
        self.assertEqual(set(track[2000:5000]), {0})
        self.assertEqual(set(track[5000:7000]), {2})
        self.assertEqual(set(track[7000:]), {0})

    def test_a_recording_past_the_end_of_the_video_is_cut_there(self):
        placement = tour_voice.Placement("Late.", 9.5, 1.0, 1.0, 1.0, array("h", [7] * RATE))
        track = tour_voice.mix([placement], RATE, 10)
        self.assertEqual(len(track), 10 * RATE)
        self.assertEqual(set(track[9500:]), {7})

    def test_the_wav_file_is_mono_16_bit_at_the_rate_with_the_samples(self):
        samples = array("h", [0, 1, -1, 32767, -32768])
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "voice.wav"
            tour_voice.write_wav(path, samples, 24000)
            with wave.open(str(path), "rb") as read:
                self.assertEqual((read.getnchannels(), read.getsampwidth(), read.getframerate()), (1, 2, 24000))
                stored = array("h", read.readframes(read.getnframes()))
        if sys.byteorder == "big":
            stored.byteswap()
        self.assertEqual(stored, samples)


class PronunciationTests(unittest.TestCase):
    @staticmethod
    def phonemize(text: str) -> str:
        """A stand-in for the model's own reading: the text in brackets."""
        return f"[{text}]"

    def test_a_name_is_spoken_as_given_and_the_rest_as_the_model_reads_it(self):
        spoken = tour_voice.with_pronunciations("This is Kinetra Lab, called Kinetra.", self.phonemize, {"Kinetra": "KN"})
        self.assertEqual(spoken, "[This is] KN [Lab, called] KN[.]")

    def test_a_possessive_and_a_hyphen_stay_with_the_name(self):
        self.assertEqual(tour_voice.with_pronunciations("Kinetra's engine", self.phonemize, {"Kinetra": "KN"}), "KNz [engine]")
        self.assertEqual(tour_voice.with_pronunciations("Kinetra-Lab", self.phonemize, {"Kinetra": "KN"}), "KN[-Lab]")

    def test_text_without_a_name_is_left_to_the_model(self):
        self.assertIsNone(tour_voice.with_pronunciations("No name, not even kinetra or Kinetrax.", self.phonemize, {"Kinetra": "KN"}))
        self.assertIsNone(tour_voice.with_pronunciations("Kinetra.", self.phonemize, {}))

    def test_kinetra_is_said_as_the_user_chose(self):
        self.assertEqual(tour_voice.PRONUNCIATIONS["Kinetra"], "kinˈeːtɹɑ")


class VoiceToolTests(unittest.TestCase):
    def test_the_tool_writes_the_track_and_reports_every_line(self):
        made: list[tuple[Path, Path, str]] = []

        def voice_synthesizer(model: Path, voices: Path, voice: str) -> tour_voice.Synthesizer:
            made.append((model, voices, voice))
            return Voice()

        tour = transcript(lines=[line(1, "Ten chars."), line(5, "Twenty characters...")], seconds=60)
        with tempfile.TemporaryDirectory() as directory:
            path, output = write_transcript(directory, tour), Path(directory) / "voice.wav"
            status, out, err = run(
                tour_voice,
                [str(path), str(output), "--model", "model.onnx", "--voices", "voices.bin"],
                voice_synthesizer=voice_synthesizer,
            )
            with wave.open(str(output), "rb") as read:
                self.assertEqual(read.getnframes(), 60 * RATE)
        self.assertEqual((status, err), (0, ""))
        self.assertEqual(made, [(Path("model.onnx"), Path("voices.bin"), tour_voice.DEFAULT_VOICE)])
        report = out.splitlines()
        self.assertEqual(len(report), 3)
        self.assertRegex(report[0], r"^\s+1\.0 s\s+1\.0 of\s+3\.9 s\s+Ten chars\.$")
        self.assertRegex(report[2], r"voice\.wav: 2 lines, 3 s of voice in 60 s$")

    def test_the_tool_exits_1_with_the_reason_and_writes_no_track(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / "voice.wav"
            arguments = [str(output), "--model", str(Path(directory) / "no-model.onnx"), "--voices", "voices.bin"]
            silent = str(write_transcript(directory, transcript()))
            status, out, err = run(tour_voice, [silent, *arguments], voice_synthesizer=lambda *_: Voice())
            self.assertEqual((status, out), (1, ""))
            self.assertRegex(err, r"^tour_voice: .*holds no spoken lines")
            # Without a stand-in the tool needs the voice package and the model; neither is
            # there, and which one it misses first depends on the machine.
            spoken = str(write_transcript(directory, transcript(lines=[line(1, "Hello.")])))
            status, out, err = run(tour_voice, [spoken, *arguments])
            self.assertEqual((status, out), (1, ""))
            self.assertRegex(err, r"^tour_voice: .*(kokoro-onnx package|no-model\.onnx not found)")
            self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
