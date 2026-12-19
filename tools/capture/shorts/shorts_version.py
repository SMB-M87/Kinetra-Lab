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
    if not (FOLDER / f"short{number}.py").is_file():
        raise SystemExit(f"shorts: {NAME} has no short {number} ({FOLDER.name}/short{number}.py)")
    return importlib.import_module(f"short{number}")
