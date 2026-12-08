"""Speaks the lines of one short with the Kokoro voice of the v0.2.0 video (af_heart).

It runs that video's speak.py on the short's scenes: one WAV per line, named by a hash of its
text, so a changed line is spoken again and the others are kept.

Usage: voice.py SHORT   (KINETRA_FILM_WORK, KINETRA_FILM_VOICE and KINETRA_SHORTS_VERSION set by film.sh)
"""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.append(str(HERE.parent / "releases" / "v0_2_0"))

import shorts_version  # noqa: E402  the version's scripts

import speak  # noqa: E402  the v0.2.0 voice step


def main() -> None:
    script = shorts_version.script(sys.argv[1])
    # A number among a scene's lines is a pause (cut.py), nothing to speak.
    speak.SCENES = [dict(scene, lines=[line for line in scene["lines"] if isinstance(line, str)])
                    for scene in script.SCENES]
    speak.main()


if __name__ == "__main__":
    main()
