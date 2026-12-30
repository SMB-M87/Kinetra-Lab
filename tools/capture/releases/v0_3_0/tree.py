from __future__ import annotations

import json
import sys
from pathlib import Path

from fifty import EYE, FIRE, FONT, GLOW, GRAZER, GROUND, HEIGHT, INK, SMOOTH, WIDTH, encode, mixed, rise
from PIL import Image, ImageDraw, ImageFont

SECONDS = 9
LEFT, RIGHT, TOP, BOTTOM = 150, 1770, 190, 930
CLIMB_FROM, CLIMB_SECONDS = 1.0, 4.6
MET = CLIMB_FROM + CLIMB_SECONDS
LINE, LIT = (120, 88, 40), (255, 178, 64)


class Tree:
    def __init__(self, told: dict):
        self.founder, self.now = told["founder"], told["tick"]
        self.parent = {row["id"]: row["parent"] for row in told["creatures"] if row["id"] != self.founder}
        self.born = {row["id"]: row["born"] for row in told["creatures"]}
        self.children: dict[int, list[int]] = {name: [] for name in self.born}
        for name, parent in self.parent.items():
            self.children[parent].append(name)
        self.living = [row["id"] for row in told["creatures"] if row["lives"]]
        self.slot: dict[int, int] = {}
        self.x: dict[int, float] = {}
        self.place(self.founder)

    def place(self, name: int) -> float:
        below = [self.place(child) for child in sorted(self.children[name], key=self.born.get)]
        if name in self.living:
            self.slot[name] = len(self.slot)
            below.append(LEFT + (RIGHT - LEFT) * self.slot[name] / (len(self.living) - 1))
        self.x[name] = sum(below) / len(below)
        return self.x[name]

    def y(self, tick: float) -> float:
        first = self.born[self.founder]
        return TOP + (BOTTOM - TOP) * (tick - first) / (self.now - first)

    def lines(self) -> list[tuple[tuple[float, float], tuple[float, float]]]:
        stems = [((LEFT + (RIGHT - LEFT) * slot / (len(self.living) - 1), BOTTOM), (self.x[name], self.y(self.born[name])))
                 for name, slot in self.slot.items()]
        return stems + [((self.x[name], self.y(self.born[name])), (self.x[parent], self.y(self.born[parent])))
                        for name, parent in self.parent.items()]


class Drawing:
    def __init__(self, tree: Tree):
        self.tree = tree
        self.font = ImageFont.truetype(FONT, 46 * SMOOTH)

    def dot(self, x: float, y: float, radius: float, color: tuple) -> None:
        self.draw.ellipse([(x - radius) * SMOOTH, (y - radius) * SMOOTH, (x + radius) * SMOOTH, (y + radius) * SMOOTH],
                          fill=color)

    def frame(self, now: float) -> Image.Image:
        image = Image.new("RGB", (WIDTH * SMOOTH, HEIGHT * SMOOTH), GROUND)
        self.draw = ImageDraw.Draw(image)
        climbed = BOTTOM - (BOTTOM - TOP) * rise(now, CLIMB_FROM, CLIMB_SECONDS)
        lit = TOP + (BOTTOM - TOP) * rise(now, MET + 0.2, 1.4) if now > MET + 0.2 else TOP - 1
        for (x, y), (up_x, up_y) in self.tree.lines():
            if y > climbed:
                part = min(1.0, (y - climbed) / max(1e-6, y - up_y))
                self.draw.line([x * SMOOTH, y * SMOOTH, (x + (up_x - x) * part) * SMOOTH, (y + (up_y - y) * part) * SMOOTH],
                               fill=LIT if up_y < lit else LINE, width=4 * SMOOTH)
        for name in self.tree.born:
            x, y = self.tree.x[name], self.tree.y(self.tree.born[name])
            if y >= climbed and name != self.tree.founder:
                self.dot(x, y, 6, LIT if y < lit else mixed(GROUND, GRAZER, 0.75))
        for slot in self.tree.slot.values():
            x = LEFT + (RIGHT - LEFT) * slot / (len(self.tree.living) - 1)
            here = rise(now, 0.1 + 0.6 * slot / len(self.tree.living))
            self.dot(x, BOTTOM, 11 * here, FIRE if lit >= BOTTOM - 1 else GRAZER)
            self.dot(x + 3, BOTTOM - 3, 3 * here, EYE)
        met = rise(now, MET - 0.1, 0.4)
        if met:
            x = self.tree.x[self.tree.founder]
            self.dot(x, TOP, 44 * met, mixed(GROUND, GLOW, 0.8))
            self.dot(x, TOP, 24 * met, FIRE)
            self.dot(x + 7 * met, TOP - 7 * met, 7 * met, EYE)
            self.draw.text(((x + 70) * SMOOTH, TOP * SMOOTH), f"GRAZER {self.tree.founder}", font=self.font,
                           fill=mixed(GROUND, INK, met), anchor="lm")
        return image.resize((WIDTH, HEIGHT), Image.Resampling.LANCZOS)


def main() -> None:
    told = json.loads(Path(__file__).with_name("tree.json").read_text(encoding="utf-8"))
    encode(Drawing(Tree(told)).frame, SECONDS, Path(sys.argv[1]))


if __name__ == "__main__":
    main()
