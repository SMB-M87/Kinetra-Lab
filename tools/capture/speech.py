from __future__ import annotations

import re
import sys
import wave
from array import array
from pathlib import Path
from typing import Callable

PRONUNCIATIONS = {"Kinetra": "kinˈeːtɹɑ"}

Synthesizer = Callable[[str, float], tuple[array, int]]


class SpeechError(Exception):
    pass


def write_wav(path: Path, track: array, rate: int) -> None:
    with wave.open(str(path), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(rate)
        data = array("h", track)
        if sys.byteorder == "big":
            data.byteswap()
        out.writeframes(data.tobytes())


def with_pronunciations(text: str, phonemize: Callable[[str], str], pronunciations: dict[str, str] = PRONUNCIATIONS) -> str | None:
    if not pronunciations:
        return None
    names = "|".join(re.escape(name) for name in sorted(pronunciations, key=len, reverse=True))
    pieces = re.split(rf"\b({names})('s)?\b", text)
    if len(pieces) == 1:
        return None
    spoken = []
    for index in range(0, len(pieces), 3):
        between = pieces[index]
        if between.strip():
            before = " " if between[:1].isspace() else ""
            after = " " if between[-1:].isspace() else ""
            spoken.append(before + phonemize(between.strip()) + after)
        elif between:
            spoken.append(" ")
        if index + 1 < len(pieces):
            spoken.append(pronunciations[pieces[index + 1]] + ("z" if pieces[index + 2] else ""))
    return "".join(spoken).strip()


def kokoro_synthesizer(model: Path, voices: Path, voice: str) -> Synthesizer:
    try:
        import numpy
        from kokoro_onnx import Kokoro
    except ImportError as error:
        raise SpeechError(
            f"the voice needs the kokoro-onnx package ({error}); install it with "
            "python3 -m pip install -r tools/capture/voice-requirements.txt"
        ) from error
    for file in (model, voices):
        if not file.is_file():
            raise SpeechError(f"{file} not found; tools/capture/setup_voice.sh downloads the voice model")
    kokoro = Kokoro(str(model), str(voices))
    if voice not in kokoro.get_voices():
        raise SpeechError(f"the model has no voice {voice}")

    def synthesize(text: str, speed: float) -> tuple[array, int]:
        phonemes = with_pronunciations(text, lambda piece: kokoro.tokenizer.phonemize(piece, "en-us"))
        if phonemes is None:
            samples, rate = kokoro.create(text, voice=voice, speed=speed, lang="en-us")
        else:
            samples, rate = kokoro.create(phonemes, voice=voice, speed=speed, lang="en-us", is_phonemes=True)
        clipped = numpy.clip(samples, -1.0, 1.0)
        return array("h", (clipped * 32767).astype("<i2").tobytes()), int(rate)

    return synthesize
