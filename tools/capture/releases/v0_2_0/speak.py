"""Speaks every line of story.py with the tour's Kokoro voice, one WAV per line.

A line's file is named by a hash of its text, so a changed line is spoken again and the others
are kept. Usage: speak.py (KINETRA_FILM_WORK and KINETRA_FILM_VOICE set by film.sh).
"""
import hashlib
import os
import sys
from pathlib import Path

import onnxruntime as rt

from story import SCENES

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))
from tour_voice import kokoro_synthesizer, write_wav  # noqa: E402

WORK = Path(os.environ["KINETRA_FILM_WORK"])
VOICE = Path(os.environ.get("KINETRA_FILM_VOICE", "."))

_session = rt.InferenceSession


def _limited_session(*args, **kwargs):
    # A hosted runner has four cores; two threads leave room for the encoder.
    options = kwargs.get("sess_options") or rt.SessionOptions()
    options.intra_op_num_threads = 2
    options.inter_op_num_threads = 1
    kwargs["sess_options"] = options
    return _session(*args, **kwargs)


def line_path(text: str) -> Path:
    return WORK / "voice" / (hashlib.sha1(text.encode()).hexdigest()[:12] + ".wav")


def main() -> None:
    rt.InferenceSession = _limited_session
    (WORK / "voice").mkdir(exist_ok=True)
    speak = None
    for scene in SCENES:
        for text in scene["lines"]:
            path = line_path(text)
            if path.exists():
                continue
            if speak is None:
                speak = kokoro_synthesizer(VOICE / "kokoro-v1.0.onnx", VOICE / "voices-v1.0.bin", "af_heart")
            samples, rate = speak(text, 1.0)
            write_wav(path, samples, rate)
            print(f"{len(samples) / rate:5.1f} s  {text}", flush=True)


if __name__ == "__main__":
    main()
