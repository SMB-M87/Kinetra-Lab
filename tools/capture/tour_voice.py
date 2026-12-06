#!/usr/bin/env python3
"""Makes the voice track of the tour video from the tour's transcript.

The transcript (`kinetra_capture --tour ... --transcript FILE`) holds every spoken line with
the second it starts at in the picture. This tool lets a text-to-speech model speak each line
and places the recordings at those seconds in one WAV file as long as the video, which
capture_tour.sh joins with the picture. See tools/capture/README.md#the-tour-video.

Usage: tour_voice.py TRANSCRIPT OUTPUT.wav --model FILE --voices FILE [--voice NAME]
  TRANSCRIPT  the tour's transcript
  OUTPUT      the WAV file to write: mono, 16 bits, at the model's sample rate
  --model     the Kokoro ONNX model (kokoro-v1.0.onnx); setup_voice.sh downloads it
  --voices    the Kokoro voices (voices-v1.0.bin)
  --voice     the voice that speaks (default af_heart)
Needs the kokoro-onnx package (voice-requirements.txt). Prints one line per spoken line with
its length and the time that was free for it. Exits 1 when a line cannot fit its time even
when spoken faster; the message names the line, whose text or place tour_script.cpp changes.
"""

from __future__ import annotations

import argparse
import re
import sys
import wave
from array import array
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

from tour_text import TranscriptError, duration_seconds, load_transcript  # noqa: E402

DEFAULT_VOICE = "af_heart"
# A line that runs over its time is spoken again faster, up to this factor; beyond it the
# voice would sound hurried, and tour_script.cpp has to give the line more time.
FASTEST_SPEED = 1.15
# Silence kept between the end of a line and the start of the next, in seconds.
BREATH_SECONDS = 0.15

# How the voice says a name that the model says otherwise, in Kokoro's phonemes. The transcript
# and the description keep the written name. Kinetra as the user says it, "Kineeeetra" with the
# closed e of the French "nez", chosen by ear from five samples on 2026-12-06 (issue 541); the
# model's own reading is "KAIN-tra".
PRONUNCIATIONS = {"Kinetra": "kinˈeːtɹɑ"}

# Speaks `text` at `speed` (1 is the voice's own pace): 16-bit mono samples and their rate.
Synthesizer = Callable[[str, float], tuple[array, int]]


@dataclass(frozen=True)
class Placement:
    """One spoken line in the track: where its recording starts and how it was spoken."""

    text: str
    start_seconds: float
    available_seconds: float
    seconds: float
    speed: float
    samples: array


def available_seconds(transcript: dict) -> list[float]:
    """The seconds each line may take: until the next line starts, or the video ends."""
    lines = transcript["lines"]
    ends = [line["seconds"] for line in lines[1:]] + [duration_seconds(transcript)]
    return [end - line["seconds"] - BREATH_SECONDS for line, end in zip(lines, ends)]


def place_lines(transcript: dict, synthesize: Synthesizer) -> tuple[list[Placement], int]:
    """Speaks every line of `transcript` and returns the placements with the sample rate.

    A line longer than its time is spoken once more, faster by what it lacks. Raises
    TranscriptError naming the first line that still does not fit, or when the model changes its
    sample rate between lines.
    """
    placements: list[Placement] = []
    track_rate = 0
    for line, available in zip(transcript["lines"], available_seconds(transcript)):
        speed = 1.0
        samples, rate = synthesize(line["text"], speed)
        seconds = len(samples) / rate
        if seconds > available:
            speed = min(FASTEST_SPEED, seconds / available * 1.02)
            samples, rate = synthesize(line["text"], speed)
            seconds = len(samples) / rate
        if seconds > available:
            raise TranscriptError(
                f"the line at {line['seconds']:.1f} s takes {seconds:.1f} s, spoken {speed:.2f} times as "
                f"fast, and has {available:.1f} s: \"{line['text']}\""
            )
        if track_rate and rate != track_rate:
            raise TranscriptError(f"the voice changed its sample rate from {track_rate} to {rate}")
        track_rate = rate
        placements.append(Placement(line["text"], line["seconds"], available, seconds, speed, samples))
    return placements, track_rate


def mix(placements: list[Placement], rate: int, seconds: float) -> array:
    """A track of `seconds` at `rate` with every placement's samples at its start; silence
    elsewhere. Placements do not overlap, so a line replaces the silence it lies on."""
    track = array("h", bytes(2 * round(seconds * rate)))
    for placement in placements:
        start = round(placement.start_seconds * rate)
        # A recording that would run past the end of the video is cut there.
        samples = placement.samples[: max(0, len(track) - start)]
        track[start : start + len(samples)] = samples
    return track


def write_wav(path: Path, track: array, rate: int) -> None:
    """Writes `track` as a mono 16-bit WAV file."""
    with wave.open(str(path), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(rate)
        data = array("h", track)
        if sys.byteorder == "big":
            data.byteswap()
        out.writeframes(data.tobytes())


def with_pronunciations(text: str, phonemize: Callable[[str], str], pronunciations: dict[str, str] = PRONUNCIATIONS) -> str | None:
    """`text` as phonemes, with each name of `pronunciations` spoken as given; None when it names
    none of them, so the model reads the text as it is. The rest of the text is phonemized by
    `phonemize` in pieces between the names, and a possessive "'s" stays with its name."""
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
    """A synthesizer that speaks with the Kokoro model in `model` and the voice `voice`."""
    try:
        import numpy
        from kokoro_onnx import Kokoro
    except ImportError as error:
        raise TranscriptError(
            f"the voice needs the kokoro-onnx package ({error}); install it with "
            "python3 -m pip install -r tools/capture/voice-requirements.txt"
        ) from error
    for file in (model, voices):
        if not file.is_file():
            raise TranscriptError(f"{file} not found; tools/capture/setup_voice.sh downloads the voice model")
    kokoro = Kokoro(str(model), str(voices))
    if voice not in kokoro.get_voices():
        raise TranscriptError(f"the model has no voice {voice}")

    def synthesize(text: str, speed: float) -> tuple[array, int]:
        phonemes = with_pronunciations(text, lambda piece: kokoro.tokenizer.phonemize(piece, "en-us"))
        if phonemes is None:
            samples, rate = kokoro.create(text, voice=voice, speed=speed, lang="en-us")
        else:
            samples, rate = kokoro.create(phonemes, voice=voice, speed=speed, lang="en-us", is_phonemes=True)
        clipped = numpy.clip(samples, -1.0, 1.0)
        return array("h", (clipped * 32767).astype("<i2").tobytes()), int(rate)

    return synthesize


def main(arguments: list[str], voice_synthesizer: Callable[[Path, Path, str], Synthesizer] = kokoro_synthesizer) -> int:
    """Runs the tool; `voice_synthesizer` makes the synthesizer from --model, --voices, --voice."""
    parser = argparse.ArgumentParser(description="Voice track of the tour video.")
    parser.add_argument("transcript", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--model", type=Path, required=True)
    parser.add_argument("--voices", type=Path, required=True)
    parser.add_argument("--voice", default=DEFAULT_VOICE)
    options = parser.parse_args(arguments)
    try:
        transcript = load_transcript(options.transcript)
        if not transcript["lines"]:
            raise TranscriptError(f"{options.transcript} holds no spoken lines")
        placements, rate = place_lines(transcript, voice_synthesizer(options.model, options.voices, options.voice))
        write_wav(options.output, mix(placements, rate, duration_seconds(transcript)), rate)
    except (TranscriptError, OSError) as error:
        print(f"tour_voice: {error}", file=sys.stderr)
        return 1
    for placement in placements:
        faster = f", {placement.speed:.2f} times as fast" if placement.speed != 1 else ""
        print(
            f"{placement.start_seconds:7.1f} s  {placement.seconds:4.1f} of {placement.available_seconds:4.1f} s"
            f"{faster}  {placement.text[:60]}"
        )
    spoken = sum(placement.seconds for placement in placements)
    print(f"{options.output}: {len(placements)} lines, {spoken:.0f} s of voice in {duration_seconds(transcript):.0f} s")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
