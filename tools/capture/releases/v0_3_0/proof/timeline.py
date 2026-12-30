import os
from pathlib import Path

RATE = 30
NAME = os.environ.get("PROOF_VERSION", "b")
WORK = Path(os.environ["PROOF_WORK"])
VOICE = Path(os.environ["PROOF_VOICE"])
FOLDER = WORK / NAME

TEXT = {
    "a": "Watch this.",
    "b": "Effortless.",
    "c": "That... was take five.",
    "t1": "Take one.",
    "t2": "Take two. Same mistake.",
    "t3": "Three.",
    "t4": "Oh, I liked four.",
    "m1": "They practice where you can't see them.",
    "m2": "In one minute, these four riders fell thirty-three times.",
    "m3": "You were never supposed to see this.",
    "m4": "You're welcome.",
    "k1": "I'm Kinetra. I run these worlds.",
    "k2": "And I hide things from you.",
}
SHAPED = {
    "t3": [dict(say="Three.", speed=1.0)],
    "m2": [dict(say="In one minute, these four riders fell, thirty-three times.", speed=0.84)],
    "m3": [dict(say="You were never supposed to see this.", speed=0.8)],
    "k2": [dict(say="And I hide -things from you.")],
}

VERSIONS = {
    "b": dict(
        shots=dict(hero=117, freeze=61, rew=24, t1=48, t2=51, t3=45, t4=76, f0=22, f1=22, f2=22, f3=22,
                   grid=99, six=96, w0=24, w1=24, w2=24, title=126),
        takes=dict(hero="five", rew="rewind", t1="one", t2=("one", "two"), t3="three", t4="four", six="six"),
        begin=dict(six=6),
        hits=dict(t1=19, t2=19, t3=28, t4=33, six=46),
        marks=dict(take_five=25, zero=52, bells=1.75, push=0, reveal=17),
        lines=dict(a=("hero", 0.35), b=("hero", 3.0), c=("freeze", 0.35), t1=("t1", 0.05), t2=("t2", 0.03),
                   t3=("t3", 0.08), t4=("t4", 1.25), m1=("f0", 0.3), m2=("grid", -0.35), m3=("six", 0.12),
                   m4=("six", 2.15), k1=("w0", 0.1), k2=("title", 0.25)),
    ),
    "a": dict(
        shots=dict(hero=125, freeze=95, rew=24, t1=55, t2=87, t3=45, t4=86, f0=22, f1=22, f2=22, f3=22,
                   grid=99, six=112, w0=35, w1=35, w2=35, title=126),
        takes=dict(hero="five-long", rew="rewind-long", t1="one-long", t2=("one-slow", "two-slow"),
                   t3="three", t4="four-slow", six="six-slow"),
        begin=dict(t1=2, t2=1),
        hits=dict(t1=26, t2=27, t3=28, t4=33, six=55),
        marks=dict(take_five=56, zero=61, bells=1.9, push=0.05, reveal=18),
        lines=dict(a=("hero", 0.35), b=("hero", 3.0), c=("freeze", 0.35), t1=("t1", 0.05), t2=("t2", 0.03),
                   t3=("t3", 0.08), t4=("t4", 1.25), m1=("f0", 0.3), m2=("grid", -0.42), m3=("six", 0.12),
                   m4=("six", 2.42), k1=("w0", 0.1), k2=("title", 0.25)),
    ),
}
VERSION = VERSIONS[NAME]
SHOTS, TAKES, BEGIN, HITS, MARKS = (VERSION[key] for key in ("shots", "takes", "begin", "hits", "marks"))

START, FRAMES = {}, 0
for _shot, _length in SHOTS.items():
    START[_shot] = FRAMES
    FRAMES += _length
SECONDS = FRAMES / RATE


def at(shot: str, seconds: float = 0) -> float:
    return START[shot] / RATE + seconds


LINES = {key: at(*place) for key, place in VERSION["lines"].items()}
