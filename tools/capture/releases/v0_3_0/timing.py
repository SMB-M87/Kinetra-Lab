from __future__ import annotations

from typing import Callable

FPS = 30


class TimingError(Exception):
    pass


def pictures(cuts: list[tuple]) -> list[int]:
    shown: list[int] = []
    for first, last, *pace in cuts:
        step = pace[0] if pace else 1
        count = int((last - first) / step) + 1
        shown += [first + int(index * step) for index in range(count)]
    return shown


def placed(scene: dict, seconds_of: Callable[[str], float]) -> dict:
    shown = pictures(scene["cuts"])
    lines, end = [], 0.0
    for line in scene["lines"]:
        start = end + line.get("pause", 0.35)
        if "at" in line:
            waits = next((index for index, picture in enumerate(shown) if picture >= line["at"]), None)
            if waits is None:
                raise TimingError(f"{scene['id']}: the cut has no picture {line['at']} for \"{line['text']}\"")
            start = max(end, waits / FPS)
        end = start + seconds_of(line["text"])
        first, last = round(start * FPS), round(end * FPS)
        if last >= len(shown):
            raise TimingError(f"{scene['id']}: \"{line['text']}\" ends {last - len(shown) + 1} pictures after the cut")
        low, high = line["seen"]
        if shown[first] < low or shown[last] > high:
            raise TimingError(f"{scene['id']}: \"{line['text']}\" is spoken over pictures {shown[first]} to "
                              f"{shown[last]}, and what it says is seen from {low} to {high}")
        lines.append(dict(line, start=start, end=end, first=shown[first], last=shown[last]))
    length = min(len(shown), round((end + scene.get("tail", 0.5)) * FPS))
    return dict(scene, lines=lines, pictures=shown[:length], frames=length + round(scene.get("black", 0) * FPS))


def film(scenes: list[dict], seconds_of: Callable[[str], float]) -> list[dict]:
    out, at = [], 0
    for scene in scenes:
        out.append(dict(placed(scene, seconds_of), at=at))
        at += out[-1]["frames"]
    return out
