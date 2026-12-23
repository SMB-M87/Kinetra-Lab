from __future__ import annotations

import sys
import tempfile
import unittest
import wave
from array import array
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "capture"))

import speech  # noqa: E402


class WavTests(unittest.TestCase):
    def test_the_wav_file_is_mono_16_bit_at_the_rate_with_the_samples(self):
        samples = array("h", [0, 1, -1, 32767, -32768])
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "voice.wav"
            speech.write_wav(path, samples, 24000)
            with wave.open(str(path), "rb") as read:
                self.assertEqual((read.getnchannels(), read.getsampwidth(), read.getframerate()), (1, 2, 24000))
                stored = array("h", read.readframes(read.getnframes()))
        if sys.byteorder == "big":
            stored.byteswap()
        self.assertEqual(stored, samples)


class PronunciationTests(unittest.TestCase):
    @staticmethod
    def phonemize(text: str) -> str:
        return f"[{text}]"

    def test_a_name_is_spoken_as_given_and_the_rest_as_the_model_reads_it(self):
        spoken = speech.with_pronunciations("This is Kinetra Lab, called Kinetra.", self.phonemize, {"Kinetra": "KN"})
        self.assertEqual(spoken, "[This is] KN [Lab, called] KN[.]")

    def test_a_possessive_and_a_hyphen_stay_with_the_name(self):
        self.assertEqual(speech.with_pronunciations("Kinetra's engine", self.phonemize, {"Kinetra": "KN"}), "KNz [engine]")
        self.assertEqual(speech.with_pronunciations("Kinetra-Lab", self.phonemize, {"Kinetra": "KN"}), "KN[-Lab]")

    def test_text_without_a_name_is_left_to_the_model(self):
        self.assertIsNone(speech.with_pronunciations("No name, not even kinetra or Kinetrax.", self.phonemize, {"Kinetra": "KN"}))
        self.assertIsNone(speech.with_pronunciations("Kinetra.", self.phonemize, {}))

    def test_kinetra_is_said_as_the_user_chose(self):
        self.assertEqual(speech.PRONUNCIATIONS["Kinetra"], "kinˈeːtɹɑ")


class SynthesizerTests(unittest.TestCase):
    def test_a_missing_package_or_model_is_named(self):
        with self.assertRaisesRegex(speech.SpeechError, r"kokoro-onnx package|no-model\.onnx not found"):
            speech.kokoro_synthesizer(Path("no-model.onnx"), Path("no-voices.bin"), "af_heart")


if __name__ == "__main__":
    unittest.main()
