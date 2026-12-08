"""Speaks the lines of one short with the Kokoro voice of the v0.2.0 video (af_heart).

It runs that video's speak.py on the short's scenes: one WAV per line, named by a hash of its
text, so a changed line is spoken again and the others are kept.

Usage: voice.py SHORT   (KINETRA_FILM_WORK and KINETRA_FILM_VOICE set by film.sh)
"""
import importlib
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.append(str(HERE.parent / "releases" / "v0_2_0"))

import speak  # noqa: E402  the v0.2.0 voice step


def main() -> None:
    script = importlib.import_module(f"short{sys.argv[1]}")
    speak.SCENES = script.SCENES
    speak.main()


if __name__ == "__main__":
    main()
