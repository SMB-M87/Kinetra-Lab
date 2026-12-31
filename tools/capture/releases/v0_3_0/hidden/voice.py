from __future__ import annotations

import sys
from array import array
from pathlib import Path

from .footage import WORK
from .timeline import LINES

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from speech import kokoro_synthesizer, write_wav  # noqa: E402

VOICE = WORK / "voice"
SPEAKER, SPEED = "af_heart", 1.0
QUIET = 330
TOLERANCE = 0.02


def heard_until(samples: array, rate: int) -> float:
    last = next(place for place in range(len(samples) - 1, 0, -1) if abs(samples[place]) > QUIET)
    return last / rate


def main(models: str) -> None:
    speak = kokoro_synthesizer(Path(models) / "kokoro-v1.0.onnx", Path(models) / "voices-v1.0.bin", SPEAKER)
    VOICE.mkdir(parents=True, exist_ok=True)
    for line in LINES:
        samples, rate = speak(line.text, SPEED)
        write_wav(VOICE / f"{line.key}.wav", samples, rate)
        until = heard_until(samples, rate)
        print(f"{line.key:16} {until:5.2f} s, planned {line.seconds:5.2f}  {line.text}")
        if until > line.seconds + TOLERANCE:
            raise SystemExit(f"hidden: line {line.key} takes {until:.2f} s and the timeline gives it {line.seconds}")


if __name__ == "__main__":
    main(*sys.argv[1:])
