from __future__ import annotations

import re
import sys
from pathlib import Path

import numpy as np
from kokoro_onnx import Kokoro

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from speech import with_pronunciations  # noqa: E402
from stress import stressed  # noqa: E402

PROSODY = slice(128, 256)


def sentences(text: str) -> list[str]:
    return re.findall(r"\S.*?[.!?]+(?=\s|$)|\S.*$", text)


def styled(kokoro: Kokoro, settings: dict) -> np.ndarray:
    style = sum(share * kokoro.get_voice_style(name) for name, share in settings["voices"].items())
    if settings.get("style_row") is not None:
        style = np.repeat(style[settings["style_row"]][None], len(style), axis=0)
    if settings.get("expression", 1.0) != 1.0:
        middle = np.mean([kokoro.get_voice_style(name) for name in kokoro.get_voices() if name[0] in "ab"], axis=0)
        style = style.copy()
        style[..., PROSODY] = middle[..., PROSODY] + settings["expression"] * (style - middle)[..., PROSODY]
    return style.astype(np.float32)


class KokoroVoice:
    def __init__(self, folder: Path):
        self.kokoro = Kokoro(str(folder / "kokoro-v1.0.onnx"), str(folder / "voices-v1.0.bin"))

    def phonemes(self, text: str) -> str:
        def phonemize(piece: str) -> str:
            return stressed(piece, lambda plain: self.kokoro.tokenizer.phonemize(plain, "en-us"))
        return with_pronunciations(text, phonemize) or phonemize(text)

    def segments(self, text: str, settings: dict) -> list[dict]:
        shaped = settings.get("lines", {}).get(text)
        if shaped:
            return shaped
        return [dict(say=part) for part in (sentences(text) if settings.get("by_sentence") else [text])]

    def speak(self, text: str, settings: dict) -> tuple[np.ndarray, int]:
        style = styled(self.kokoro, settings)
        segments = self.segments(text, settings)
        parts = []
        for index, segment in enumerate(segments):
            samples, rate = self.kokoro.create(self.phonemes(segment["say"]), voice=style, lang="en-us",
                                               speed=segment.get("speed", settings.get("speed", 1.0)), is_phonemes=True)
            parts.append(np.asarray(samples, np.float32))
            if index + 1 < len(segments):
                pause = segment.get("pause", settings.get("sentence_pause", 0.0))
                parts.append(np.zeros(int(pause * rate), np.float32))
        return np.concatenate(parts), rate
