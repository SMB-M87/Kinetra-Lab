from __future__ import annotations

import json
import subprocess
import sys
from collections.abc import Callable
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

WIDTH, HEIGHT, RATE, SECONDS = 1920, 1080, 30, 25
FONT = "/usr/share/fonts/opentype/inter/Inter-SemiBold.otf"
GROUND, MEADOW, RIFT = (9, 14, 12), (17, 28, 21), (24, 11, 30)
RIFT_EDGE, MEADOW_EDGE = (76, 77, 84), (44, 66, 52)
GRAZER, EYE, FIRE, GLOW = (217, 140, 10), (255, 246, 224), (255, 196, 92), (124, 58, 14)
YARD, WALL, ROOF, INK = (12, 14, 12), (168, 116, 68), (226, 152, 88), (245, 243, 234)
WATER, FORD, STONE = (27, 72, 110), (66, 124, 160), (192, 200, 206)
SMOOTH = 2
RIVER_X, RIVER_WIDTH = 1500, 74
FIELDS = {"rift": (60, 345, 720, 735), "meadow": (780, 345, 1440, 735)}
FOUNDED = {"meadow": (0.3, 1.5), "rift": (4.6, 5.6)}
LIT = {"meadow": (2.0, 4.0), "rift": (6.2, 8.0)}
HOUSED = {"meadow": (10.6, 12.4), "rift": (10.6, 12.4)}
RIVER_AT = 20.0


def rise(now: float, start: float, length: float = 0.35) -> float:
    part = min(1.0, max(0.0, (now - start) / length))
    return part * part * (3 - 2 * part)


def mixed(low: tuple, high: tuple, part: float) -> tuple:
    return tuple(round(a + (b - a) * part) for a, b in zip(low, high))


def places(field: tuple) -> list[tuple[float, float]]:
    left, top, right, bottom = field
    across, down = (right - left) / 10, (bottom - top) / 5
    return [(left + across * (index % 10 + 0.5), top + down * (index // 10 + 0.5)) for index in range(50)]


def moments(ticks: list, span: tuple[float, float]) -> list[float | None]:
    order = sorted(index for index, tick in enumerate(ticks) if tick is not None)
    order.sort(key=lambda index: ticks[index])
    out: list[float | None] = [None] * len(ticks)
    for rank, index in enumerate(order):
        out[index] = span[0] + (span[1] - span[0]) * rank / max(1, len(order) - 1)
    return out


class Drawing:
    def __init__(self, families: dict[str, list[dict]]):
        self.families = {}
        for start, field in FIELDS.items():
            rows = families[start]
            founded = [FOUNDED[start][0] + (FOUNDED[start][1] - FOUNDED[start][0]) * index / 49 for index in range(50)]
            self.families[start] = list(zip(places(field), founded, moments([row["fire"] for row in rows], LIT[start]),
                                            moments([row["hut"] for row in rows], HOUSED[start])))
        self.font = ImageFont.truetype(FONT, 58 * SMOOTH)

    def ellipse(self, x: float, y: float, radius: float, color: tuple) -> None:
        self.draw.ellipse([(x - radius) * SMOOTH, (y - radius) * SMOOTH, (x + radius) * SMOOTH, (y + radius) * SMOOTH],
                          fill=color)

    def box(self, left: float, top: float, right: float, bottom: float, color: tuple, edge: tuple | None = None) -> None:
        self.draw.rectangle([left * SMOOTH, top * SMOOTH, right * SMOOTH, bottom * SMOOTH], fill=color, outline=edge,
                            width=4 * SMOOTH if edge else 0)

    def river(self, part: float) -> None:
        self.box(RIVER_X, 0, RIVER_X + RIVER_WIDTH, HEIGHT, mixed(GROUND, WATER, part))
        self.box(RIVER_X, 480, RIVER_X + RIVER_WIDTH, 600, mixed(GROUND, FORD, part))
        for index in range(12):
            self.ellipse(RIVER_X + 13 + 24 * (index % 3), 495 + 30 * (index // 3), 7, mixed(GROUND, STONE, part))
        for index in range(28):
            x, y = 1640 + 210 * ((index * 0.618) % 1), 330 + 440 * ((index * 0.382 + index * index * 0.07) % 1)
            self.box(x - 9, y - 9, x + 9, y + 9, mixed(GROUND, STONE, part))

    def family(self, now: float, ground: tuple, place: tuple, founded: float, lit: float | None,
               housed: float | None) -> None:
        x, y = place
        here, fire, hut = rise(now, founded), rise(now, lit or SECONDS), rise(now, housed or SECONDS)
        if here == 0:
            return
        if fire > 0:
            self.ellipse(x, y, 28 * fire, mixed(ground, GLOW, 0.75 * fire))
            self.ellipse(x, y, 18 * fire, GLOW)
        if hut > 0:
            self.ellipse(x, y, 29 * hut, YARD)
            high = 15 * hut
            self.box(x - 15, y + 15 - high, x + 15, y + 15, WALL)
            self.draw.polygon([((x - 22) * SMOOTH, (y + 15 - high) * SMOOTH), ((x + 22) * SMOOTH, (y + 15 - high) * SMOOTH),
                               (x * SMOOTH, (y + 15 - 2.2 * high) * SMOOTH)], fill=ROOF)
            return
        self.ellipse(x, y, 10 * here, mixed(mixed(ground, GRAZER, here), FIRE, fire))
        self.ellipse(x + 3 * here, y - 3 * here, 3 * here, EYE)

    def frame(self, now: float) -> Image.Image:
        image = Image.new("RGB", (WIDTH * SMOOTH, HEIGHT * SMOOTH), GROUND)
        self.draw = ImageDraw.Draw(image)
        if now > RIVER_AT:
            self.river(rise(now, RIVER_AT, 0.8))
        for start, ground, edge in (("meadow", MEADOW, MEADOW_EDGE), ("rift", RIFT, RIFT_EDGE)):
            field = FIELDS[start]
            seen = rise(now, FOUNDED[start][0] - 0.3)
            self.box(*field, mixed(GROUND, ground, seen), mixed(GROUND, edge, seen))
            for place, founded, lit, housed in self.families[start]:
                self.family(now, ground, place, founded, lit, housed)
            houses = sum(housed is not None and housed <= now for *_, housed in self.families[start])
            if houses:
                self.draw.text(((field[0] + field[2]) / 2 * SMOOTH, (field[1] - 60) * SMOOTH), str(houses),
                               font=self.font, fill=INK, anchor="mm")
        return image.resize((WIDTH, HEIGHT), Image.Resampling.LANCZOS)


def encode(frame: Callable[[float], Image.Image], seconds: int, output: Path) -> None:
    encoder = subprocess.Popen(["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt",
                                "rgb24", "-s", f"{WIDTH}x{HEIGHT}", "-r", str(RATE), "-i", "-", "-c:v", "libx264",
                                "-preset", "veryfast", "-crf", "14", "-pix_fmt", "yuv420p", "-f", "mp4", str(output)],
                               stdin=subprocess.PIPE)
    for index in range(seconds * RATE):
        encoder.stdin.write(frame(index / RATE).tobytes())
    encoder.stdin.close()
    if encoder.wait():
        sys.exit(f"{output.name}: ffmpeg failed")


def main() -> None:
    drawing = Drawing(json.loads(Path(__file__).with_name("fifty.json").read_text(encoding="utf-8")))
    encode(drawing.frame, SECONDS, Path(sys.argv[1]))


if __name__ == "__main__":
    main()
