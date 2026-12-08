"""The version whose shorts are made. film.sh sets KINETRA_SHORTS_VERSION, such as v0.2.0, and
that version's folder, v0_2_0, holds its catalog.py and its shortNN.py; importing this module
puts the folder first on the import path, so `import catalog` and `short01` are that version's.
"""
import importlib
import os
import sys
from pathlib import Path

NAME = os.environ.get("KINETRA_SHORTS_VERSION", "")
FOLDER = Path(__file__).resolve().parent / NAME.replace(".", "_")
if not NAME or not (FOLDER / "catalog.py").is_file():
    raise SystemExit(f"shorts: KINETRA_SHORTS_VERSION={NAME!r} names no folder with a catalog.py under "
                     f"{FOLDER.parent}")
sys.path.insert(0, str(FOLDER))


def script(number: str):
    """The module of the version's short NUMBER (shortNN.py)."""
    if not (FOLDER / f"short{number}.py").is_file():
        raise SystemExit(f"shorts: {NAME} has no short {number} ({FOLDER.name}/short{number}.py)")
    return importlib.import_module(f"short{number}")
