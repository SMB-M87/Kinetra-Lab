from __future__ import annotations

import sys
from pathlib import Path

from .timeline import LINES, SECONDS, spoken

LEAST_SHOWN, AFTER_THE_VOICE, BETWEEN = 1.0, 0.3, 0.04


def clock(seconds: float) -> str:
    thousandths = round(seconds * 1000)
    minutes, thousandths = divmod(thousandths, 60_000)
    return f"00:{minutes:02}:{thousandths // 1000:02},{thousandths % 1000:03}"


def shown() -> list[tuple[float, float, str]]:
    begins = [spoken(line)[0] for line in LINES]
    nexts = [*begins[1:], SECONDS + BETWEEN]
    return [(begin, min(max(spoken(line)[1] + AFTER_THE_VOICE, begin + LEAST_SHOWN), later - BETWEEN), line.text)
            for line, begin, later in zip(LINES, begins, nexts, strict=True)]


def captions() -> str:
    return "\n".join(f"{number}\n{clock(begin)} --> {clock(end)}\n{text}\n"
                     for number, (begin, end, text) in enumerate(shown(), 1))


if __name__ == "__main__":
    Path(sys.argv[1]).write_text(captions(), encoding="utf-8")
