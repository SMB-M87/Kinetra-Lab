from __future__ import annotations

import re
from typing import Callable

VOWELS = "aeiouæɐɑɒɔəɚɛɜɪʊʌᵻ"


class StressError(Exception):
    pass


def raised(word: str) -> str:
    if "ˈ" in word:
        return word
    if "ˌ" in word:
        return word.replace("ˌ", "ˈ", 1)
    return re.sub(f"([{VOWELS}])", r"ˈ\1", word, count=1)


def lowered(word: str) -> str:
    return word.replace("ˌ", "").replace("ˈ", "ˌ")


def stressed(text: str, phonemize: Callable[[str], str]) -> str:
    words = text.split()
    marks = [word[0] if word[0] in "+-" and len(word) > 1 else "" for word in words]
    plain = [word[len(mark):] for word, mark in zip(words, marks)]
    pieces = phonemize(" ".join(plain)).split()
    for index, mark in enumerate(marks):
        if not mark:
            continue
        place = len(phonemize(" ".join(plain[:index])).split()) if index else 0
        if len(phonemize(" ".join(plain[:index + 1])).split()) != place + 1 or place >= len(pieces):
            raise StressError(f"{plain[index]!r} in {text!r} runs together with a neighbour, so it cannot be stressed")
        pieces[place] = raised(pieces[place]) if mark == "+" else lowered(pieces[place])
    return " ".join(pieces)
