from __future__ import annotations

import importlib.util
import json
import os
import sys
import tempfile
import types
import unittest
import wave
from array import array
from pathlib import Path
from unittest import mock

CAPTURE = Path(__file__).resolve().parents[1]
sys.dont_write_bytecode = True

try:
    import numpy as np
except ImportError:
    np = None

LINE = "It has ninety seconds."
NAME_SINCE_V0_2_0 = "2746d8bdd055.wav"
FIRST_LINE = "A creature sees with thirteen eyes."
TUNED = {"voices": {"af_heart": 1.0}, "speed": 0.9, "lines": {}}


class FilmVoiceTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.work = Path(folder.name)
        story = types.ModuleType("story")
        story.SCENES = []
        onnx = types.ModuleType("onnxruntime")
        onnx.InferenceSession = None
        environment = mock.patch.dict(os.environ, KINETRA_FILM_WORK=str(self.work), KINETRA_FILM_VOICE="model")
        paths = mock.patch.object(sys, "path", [str(CAPTURE), *sys.path])
        for patch in (environment, paths):
            patch.start()
            self.addCleanup(patch.stop)
        spec = importlib.util.spec_from_file_location("film_speak", CAPTURE / "releases" / "v0_2_0" / "speak.py")
        self.speak = importlib.util.module_from_spec(spec)
        with mock.patch.dict(sys.modules, story=story, onnxruntime=onnx):
            spec.loader.exec_module(self.speak)

    def spoken(self) -> dict[str, bytes]:
        with mock.patch("builtins.print"):
            self.speak.main()
        return {path.name: path.read_bytes() for path in (self.work / "voice").iterdir()}

    def test_a_film_that_names_no_voice_keeps_the_names_the_voice_and_the_speed_of_its_lines(self):
        self.speak.SCENES = [dict(lines=[FIRST_LINE])]
        asked = []

        def synthesizer(model, voices, voice):
            asked.append((str(model), str(voices), voice))
            return lambda text, speed: asked.append((text, speed)) or (array("h", [1, -2, 3]), 24000)

        with mock.patch.object(self.speak, "kokoro_synthesizer", synthesizer):
            files = self.spoken()
        self.assertEqual(asked, [(str(Path("model/kokoro-v1.0.onnx")), str(Path("model/voices-v1.0.bin")), "af_heart"),
                                 (FIRST_LINE, 1.0)])
        self.speak.write_wav(self.work / "expected.wav", array("h", [1, -2, 3]), 24000)
        self.assertEqual(files, {NAME_SINCE_V0_2_0: (self.work / "expected.wav").read_bytes()})

    def test_a_kept_line_belongs_to_the_voice_that_spoke_it(self):
        names = [self.speak.line_path(LINE).name]
        shaped = {**TUNED, "lines": {LINE: [{"say": LINE, "speed": 0.8}]}}
        other = {**TUNED, "lines": {"Another line.": [{"say": "Another line."}]}}
        for narrator in (TUNED, {**TUNED, "speed": 0.8}, shaped):
            self.speak.NARRATOR = narrator
            names.append(self.speak.line_path(LINE).name)
        self.assertEqual(len(set(names)), 4)
        self.speak.NARRATOR = other
        self.assertEqual(self.speak.line_path(LINE).name, names[1])
        self.speak.NARRATOR = None
        self.assertEqual(self.speak.line_path(LINE).name, names[0])

    @unittest.skipUnless(np, "the samples of the tuned voice are numpy's")
    def test_a_film_that_names_a_voice_is_spoken_by_it(self):
        asked = []

        class Voice:
            def __init__(self, folder):
                asked.append(folder)

            def speak(self, text, settings):
                asked.append((text, settings))
                return np.array([0.0, 0.5, -2.0], np.float32), 24000

        module = types.ModuleType("kokoro_voice")
        module.KokoroVoice = Voice
        self.speak.SCENES = [dict(lines=[LINE])]
        self.speak.NARRATOR = TUNED
        with mock.patch.dict(sys.modules, kokoro_voice=module):
            files = self.spoken()
        self.assertEqual(asked, [Path("model"), (LINE, TUNED)])
        self.speak.write_wav(self.work / "expected.wav", array("h", [0, 16383, -32767]), 24000)
        self.assertEqual(files, {self.speak.line_path(LINE).name: (self.work / "expected.wav").read_bytes()})

    @unittest.skipUnless(np, "the tuned voice needs numpy")
    def test_kinetras_voice_speaks_a_film_with_its_pauses_and_only_what_changed_again(self):
        import test_voice_compare
        model = type("Model", (test_voice_compare.FakeKokoro,), dict(ROWS=31, STYLES={"af_heart": 1.0, "bm_two": 3.0}))
        tuned = test_voice_compare.kokoro_voice
        spoken = []

        def film(shapes: dict) -> dict[str, list[bool]]:
            self.speak.NARRATOR = tuned.kinetra(shapes)
            with mock.patch.object(tuned, "Kokoro", side_effect=lambda *_: spoken.append(model()) or spoken[-1]):
                self.spoken()
            heard = {}
            for text in ("One child. Two.", "It walks."):
                with wave.open(str(self.speak.line_path(text))) as sound:
                    self.assertEqual(sound.getframerate(), model.RATE)
                    heard[text] = [sample != 0 for sample in array("h", sound.readframes(sound.getnframes()))]
            return heard

        self.speak.SCENES = [dict(lines=["One child. Two."]), dict(lines=["It walks."])]
        said, silent = [True] * 100, [False]
        with mock.patch.dict(sys.modules, kokoro_voice=tuned):
            self.assertEqual(film({}), {"One child. Two.": said + silent * 500 + said, "It walks.": said})
            self.assertEqual([(text, speed) for text, speed, _ in spoken[0].spoken],
                             [("<One> <child.>", 0.9), ("<Two.>", 0.9), ("<It> <walks.>", 0.9)])
            shape = {"One child. Two.": [{"say": "One child.", "pause": 0.7}, {"say": "Two.", "speed": 0.85}]}
            self.assertEqual(film(shape), {"One child. Two.": said + silent * 700 + said, "It walks.": said})
            film(shape)
        self.assertEqual([[(text, speed) for text, speed, _ in voice.spoken] for voice in spoken[1:]],
                         [[("<One> <child.>", 0.9), ("<Two.>", 0.85)]])


class NarratorTests(unittest.TestCase):
    @unittest.skipUnless(np, "the tuned voice needs numpy")
    def test_a_films_shape_replaces_the_comparisons_and_stays_in_that_film(self):
        import test_voice_compare
        kinetra = test_voice_compare.kokoro_voice.kinetra
        before = kinetra()
        shape = [{"say": "What are you carrying?", "speed": 1.0}]
        film = kinetra({"What are you carrying?": shape})
        self.assertEqual(film["lines"], {**before["lines"], "What are you carrying?": shape})
        self.assertNotEqual(before["lines"]["What are you carrying?"], shape)
        self.assertEqual(kinetra(), before)

    @unittest.skipUnless(np, "the tuned voice needs numpy")
    def test_kinetras_voice_is_the_one_the_user_chose_and_takes_the_shapes_of_a_film(self):
        import test_voice_compare
        voice = test_voice_compare.kokoro_voice.kinetra({"A new line.": [{"say": "A +new line."}]})
        self.assertEqual({key: value for key, value in voice.items() if key != "lines"},
                         {"voices": {"af_heart": 1.0}, "speed": 0.9, "by_sentence": True, "sentence_pause": 0.5,
                          "style_row": 30, "expression": 1.3})
        candidates = json.loads((CAPTURE / "voices" / "candidates.json").read_text(encoding="utf-8"))["candidates"]
        chosen = next(candidate for candidate in candidates if candidate["label"] == "A")["settings"]["lines"]
        self.assertEqual(voice["lines"], {**chosen, "A new line.": [{"say": "A +new line."}]})


if __name__ == "__main__":
    unittest.main()
