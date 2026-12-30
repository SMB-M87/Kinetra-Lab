from __future__ import annotations

import json
import re
from pathlib import Path

import numpy as np
from kokoro_onnx import Kokoro
from speech import with_pronunciations
from stress import stressed

CANDIDATES = Path(__file__).resolve().parent / "voices" / "candidates.json"
PROSODY = slice(128, 256)


def kinetra(lines: dict[str, list[dict]] | None = None) -> dict:
    candidates = json.loads(CANDIDATES.read_text(encoding="utf-8"))["candidates"]
    settings = next(candidate["settings"] for candidate in candidates if candidate["id"] == "kokoro-tuned")
    return {**settings, "lines": {**settings["lines"], **(lines or {})}}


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
            return self.kokoro.tokenizer.phonemize(piece, "en-us")
        return stressed(text, lambda plain: with_pronunciations(plain, phonemize) or phonemize(plain))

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
