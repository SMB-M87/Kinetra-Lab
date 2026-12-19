import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.append(str(HERE.parent / "releases" / "v0_2_0"))

import shorts_version  # noqa: E402

import speak  # noqa: E402


def main() -> None:
    script = shorts_version.script(sys.argv[1])
    speak.SCENES = [dict(scene, lines=[line for line in scene["lines"] if isinstance(line, str)])
                    for scene in script.SCENES]
    speak.main()


if __name__ == "__main__":
    main()
