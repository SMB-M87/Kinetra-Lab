from __future__ import annotations

import re
from dataclasses import dataclass

OPENING_ENDS = "stay with it."
END_STARTS = "One child."
BETWEEN_PASSAGES = 2.0
AFTER_A_LINE = 0.6


class BenchmarkError(Exception):
    pass


@dataclass(frozen=True)
class Line:
    text: str
    pause: float


def script_lines(page: str) -> list[Line]:
    found = re.search(r"^## The script$(.*?)^## ", page, re.MULTILINE | re.DOTALL)
    if not found:
        raise BenchmarkError("the page has no section 'The script'")
    spoken: list[Line] = []
    quote = re.sub(r"^>[ ]?", "", "\n".join(row if row.startswith(">") else "" for row in found[1].splitlines()),
                   flags=re.MULTILINE)
    for paragraph in re.split(r"\n\s*\n", quote):
        text = " ".join(paragraph.split())
        if not text:
            continue
        silence = re.fullmatch(r"\*\(([\d.]+) s\)\*", text)
        if silence and spoken:
            spoken[-1] = Line(spoken[-1].text, float(silence[1]))
        elif not silence:
            spoken.append(Line(text, AFTER_A_LINE))
    return spoken


def voice_test(page: str) -> list[Line]:
    lines = script_lines(page)
    first = next((i for i, line in enumerate(lines) if line.text.endswith(OPENING_ENDS)), None)
    last = next((i for i, line in enumerate(lines) if line.text.startswith(END_STARTS)), None)
    if first is None or last is None or last <= first:
        missing = OPENING_ENDS if first is None else END_STARTS
        raise BenchmarkError(f"the voice test's passages are not in the script: no line with {missing!r} in its place")
    return [*lines[:first], Line(lines[first].text, BETWEEN_PASSAGES), *lines[last:-1], Line(lines[-1].text, 0.0)]
