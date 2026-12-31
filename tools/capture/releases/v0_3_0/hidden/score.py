from __future__ import annotations

import numpy as np

from . import timeline
from .footage import WORK
from .instruments import (RATE, bass, bell, broken, bullet, crash, disc, fire, hat, kick, machine_hum, machine_stops,
                          pad, pluck, power_chord, snare, tape_rewind, thud, tick, wheels, whoosh)
from .mixer import Bus, mixed, save
from .motion import eased
from .timeline import FALLS, SHOTS, SHOTS_FIRED, at, ends, spoken, when

FRAME = 1 / timeline.RATE
BEAT = 11 * FRAME
STEP = 0.32
MOTIF = (69, 76, 72, 76, 69, 76, 72, 79, 69, 77, 72, 77, 72, 81, 77, 84)
FIRST_CHORD, SECOND_CHORD = (57, 60, 64, 71), (57, 60, 65, 72)
LAST_CHORD = (57, 64, 69, 76)
ROOTS = (45, 41, 48, 43)
LINE = {line.key: line for line in timeline.LINES}


def play_motif(music: Bus, begin: float, end: float, gain: float, lift: int = 0, step: float = STEP) -> None:
    for place, note in enumerate(MOTIF * 4):
        if begin + place * step >= end - 0.05:
            return
        music.play(pluck(note + lift, 0.8, 0.4), begin + place * step, gain, (-1) ** place * 0.35)


def opening_music() -> Bus:
    music = Bus(6)
    for place, (root, chord) in enumerate(((45, FIRST_CHORD), (41, SECOND_CHORD))):
        music.play(pad(chord, 2.65), place * 2.55)
        music.play(bass(root - 12, 2.4), place * 2.55, 0.45)
    play_motif(music, 0.1, 0.1 + len(MOTIF) * STEP, 0.30)
    for beat in range(6):
        music.play(kick(), 0.1 + beat * 2 * STEP, 0.35)
    music.play(whoosh(1.2, 900, 4200), 0.1, 0.35)
    return music


def slowed_to_a_stop(music: Bus, stop: float) -> None:
    first, last = int((stop - 0.18) * RATE), int((stop + 0.35) * RATE)
    played = music.sound[first:last].copy()
    size = len(played)
    needle = np.cumsum(np.linspace(1, 0, size) ** 1.1)
    for channel in (0, 1):
        heard = np.interp(needle, np.arange(size), played[:, channel])
        music.sound[first:last, channel] = heard * np.linspace(1, 0.6, size)
    music.sound[last:] = 0


def clean_jump(music: Bus, effects: Bus) -> None:
    first = opening_music()
    first.play(whoosh(1.4, 700, 5000), 1.0, 0.45)
    first.play(bell(88), 3.35, 0.35)
    first.play(bell(93), 3.55, 0.28)
    slowed_to_a_stop(first, at("freeze"))
    music.add(first)
    effects.play(tape_rewind(), at("rewind"))


def first_four_takes(music: Bus, effects: Bus) -> None:
    for place, name in enumerate(("take-1", "take-2", "take-3", "take-4")):
        begin, hit = at(name), at(name, SHOTS[name].hit * FRAME)
        effects.play(tick(1800, 0.03, 160), begin, 0.5)
        for late, note in enumerate((57, 60, 64)):
            music.play(pluck(note + place, 0.35, 0.3), begin + 0.12 + late * 0.2, 0.6, (late - 1) * 0.3)
        effects.play(thud(), hit)
        if name != "take-4":
            music.play(pluck(45 + place, 0.5, 0.2), hit + 0.25, 0.6)


def drums(music: Bus, begin: float, beats: int) -> None:
    for beat in range(beats):
        now, root = begin + beat * BEAT, ROOTS[(beat // 4) % len(ROOTS)]
        music.play(kick() if beat % 2 == 0 else snare(), now, 0.85)
        if beat % 2 == 0:
            music.play(kick(), now + BEAT / 2, 0.45)
        for half in (0, 1):
            music.play(hat(), now + half * BEAT / 2, 0.5, 0.3)
            music.play(bass(root - 12, BEAT / 2 * 0.95), now + half * BEAT / 2, 0.62)
        music.play(power_chord(root, BEAT * 0.98), now, 0.42, -0.25)
        music.play(power_chord(root + 12, BEAT / 2, mute=True), now + BEAT / 2, 0.22, 0.35)


def last_beat(music: Bus, now: float) -> None:
    music.play(power_chord(45, 1.3), now, 0.5)
    music.play(crash(), now, 0.6)
    music.play(kick(), now, 0.9)


def all_the_falls(music: Bus, effects: Bus) -> None:
    begin, beats = at("fall-1"), 17
    drums(music, begin, beats)
    music.play(crash(), begin, 0.6)
    last_beat(music, begin + beats * BEAT)
    for beat in (1, 3, 5, 7):
        effects.play(thud(), begin + beat * BEAT, 0.6)
    for place in range(len(FALLS)):
        shown, side = at("grid", place * timeline.GRID_FULL / (len(FALLS) - 1) * FRAME), (place % 7 - 3) * 0.25
        effects.play(tick(900 + 22 * place), shown, 0.33, side)
        effects.play(thud(), shown + 0.35, 0.16, side)
    for place, late in enumerate((0, 0.09, 0.17, 0.3, 0.42)):
        effects.play(thud(), at("six", SHOTS["six"].hit * FRAME + 0.017 + late), 0.75, (place - 2) * 0.2)


def three_worlds(music: Bus, _: Bus) -> None:
    long = SHOTS["world-1"].frames * FRAME
    for name, root in (("world-1", 45), ("world-2", 48), ("world-3", 43)):
        music.play(kick(), at(name), 0.9)
        music.play(power_chord(root, long - 0.18), at(name), 0.45)
        music.play(bass(root - 12, long - 0.2), at(name), 0.6)
        music.play(snare(), at(name) + long / 2, 0.4)


def title_chord(music: Bus, begin: float, bells: float, gain: float = 1) -> None:
    music.play(kick(), begin, 1.1 * gain)
    music.play(crash(), begin, 0.8 * gain)
    music.play(pad(LAST_CHORD, 4.0), begin, 1.6 * gain)
    music.play(power_chord(45, 2.6), begin, 0.28 * gain)
    for place, note in enumerate((69, 76, 72, 81)):
        music.play(pluck(note, 1.2, 0.5), begin + bells + place * 0.24, 0.5 * gain, (-1) ** place * 0.3)
    music.play(bell(88), begin + bells + 0.95, 0.4 * gain)


def title(music: Bus, effects: Bus) -> None:
    effects.play(whoosh(0.5, 800, 6000), at("title") - 0.45, 0.6)
    title_chord(music, at("title"), timeline.TITLE_BELLS)
    music.fade_out(ends("title") - 0.9, ends("title"))


def reversi(music: Bus, effects: Bus) -> None:
    begin, silence = at("your-turn"), at("wrong-guess")
    music.play(pad(FIRST_CHORD, silence - begin), begin, 0.55)
    play_motif(music, begin + 0.2, silence, 0.20)
    effects.play(disc(), when("your-turn", timeline.WHITE_DISC_LANDS), 0.9)
    effects.play(tick(1320, 0.12, 40), when("first-guess", timeline.FIRST_GUESS_SHOWN), 0.35)
    effects.play(tick(1100, 0.12, 40), when("second-guess", timeline.SECOND_GUESS_SHOWN), 0.35)
    effects.play(disc(), when("wrong-guess", timeline.PLAYER_DISC_LANDS), 1.2)
    effects.play(disc(), when("wrong-guess", timeline.PLAYER_DISC_LANDS) + 0.3, 0.3, 0.2)
    effects.play(disc(), when("wrong-guess", timeline.WHITE_ANSWERS), 0.4, -0.2)


def dotio(music: Bus, effects: Bus) -> None:
    begin, pause = at("chase"), spoken(LINE["shooting-at-you"])[1]
    for place in range(int((pause - begin) / (STEP / 2))):
        music.play(bass(33, 0.14), begin + place * STEP / 2, 0.35)
        music.play(hat(0.03), begin + place * STEP / 2, 0.25, 0.3)
    for picture in SHOTS_FIRED["chase"]:
        effects.play(bullet(slowed=False), when("chase", picture), 0.42, 0.3)
    slow, long = at("aim"), SHOTS["aim"].frames * FRAME
    music.play(pad((45, 52, 57), long), slow, 0.7)
    for place in range(4):
        music.play(bass(33, 0.5), slow + place * STEP * 2.6, 0.4)
    for picture in SHOTS_FIRED["aim"]:
        effects.play(bullet(slowed=True), when("aim", picture), 0.30, 0.3)


def i4sim(music: Bus, effects: Bus) -> None:
    begin, stop = at("floor"), when("closed", timeline.MACHINE_CLOSES)
    effects.play(machine_hum(stop - begin), begin)
    play_motif(music, begin + 0.1, stop, 0.20, lift=3)
    effects.play(machine_stops(), stop, 0.8, -0.5)
    for late in (0.10, 0.24):
        effects.play(tick(1500, 0.08, 60), stop + late, 0.22, 0.2)
    music.play(bell(91), spoken(LINE["sorry"])[1] + 0.1, 0.16)


def evo(music: Bus, effects: Bus) -> None:
    begin, stop = at("night"), at("stop")
    effects.play(fire(stop - begin), begin, 0.5)
    music.play(pad((45, 57), stop - begin + 0.5), begin, 0.45)
    slowed_to_a_stop(music, stop)
    effects.silence_after(stop)
    effects.play(tick(1500, 0.06, 70), when("night", timeline.HAND_OPENS), 0.35, 0.2)
    effects.play(tick(1800, 0.05, 80), when("night", timeline.HAND_CHANGES), 0.3, 0.2)
    effects.play(tick(900, 0.08, 60), when("night", timeline.HAND_LETS_GO), 0.3, 0.2)


def earlier_versions(music: Bus, effects: Bus) -> None:
    begin = at("wall-close")
    music.play(kick(), begin, 0.7)
    music.play(pad(FIRST_CHORD, ends("wall-close") - begin), begin, 0.4)
    play_motif(music, begin + 0.1, ends("wall-close"), 0.16, step=STEP * 2)
    for name, root in (("version-1", 45), ("version-2", 48)):
        effects.play(broken(0.06), at(name), 0.4)
        music.play(kick(), at(name), 0.9)
        music.play(power_chord(root, SHOTS[name].frames * FRAME), at(name), 0.5)
    music.silence_after(ends("version-2"))


def thrown_away(music: Bus, effects: Bus) -> None:
    begin = at("wall")
    dims = begin + timeline.WALL_DIMS * FRAME
    music.play(crash(), begin, 0.6)
    drums(music, begin, round(timeline.WALL_DIMS * FRAME / BEAT))
    music.play(crash(), begin + timeline.WALL_ALL_SEEN * FRAME, 0.5)
    last_beat(music, dims)
    before = 0
    for age in range(timeline.WALL_ALL_SEEN + 1):
        seen = int(eased(age / timeline.WALL_ALL_SEEN) * 60)
        if seen > before:
            effects.play(tick(900 + 14 * seen), begin + age * FRAME, 0.26, (seen % 7 - 3) * 0.25)
        before = seen
    music.play(bell(88), dims + 0.5, 0.3)


def jump_again(music: Bus, effects: Bus) -> None:
    begin, shot = at("whole-jump"), SHOTS["whole-jump"]
    leaves, lands = begin + timeline.JUMP_LEAVES * FRAME, begin + shot.hit * FRAME
    music.add(opening_music(), begin)
    music.fade_out(ends("whole-jump") - 0.25, ends("whole-jump"))
    effects.play(wheels(leaves - begin), begin, 0.5)
    effects.play(tick(420, 0.08, 50), leaves, 0.8)
    effects.play(whoosh(lands - leaves, 700, 3000), leaves, 0.3)
    effects.play(kick(), lands, 0.9)
    effects.play(wheels(ends("whole-jump") - lands), lands, 0.5)


def left_alone(music: Bus, _: Bus) -> None:
    music.play(pad((57, 64), 3.0), at("cards"), 0.22)
    last = ends(timeline.LABS[-1])
    play_motif(music, at(timeline.LABS[0]), last, 0.42, lift=12, step=STEP / 2)
    for lab, root in zip(timeline.LABS, ROOTS, strict=True):
        music.play(kick(), at(lab), 0.7)
        for half in range(4):
            music.play(bass(root - 12, 0.14), at(lab) + half * BEAT / 2, 0.5)
    music.silence_after(at("end-card"))
    title_chord(music, at("end-card"), 0.6, 0.9)
    music.fade_out(ends("end-card") - 0.4, ends("end-card"))


def sixth_take(_: Bus, effects: Bus) -> None:
    begin, hit = at("take-6"), at("take-6", SHOTS["take-6"].hit * FRAME)
    effects.play(tick(1800, 0.03, 160), begin, 0.5)
    effects.play(wheels(hit - begin), begin, 0.55)
    effects.play(thud(), hit, 1.1)
    effects.play(broken(0.06), at("black"), 0.3)


def main() -> None:
    music, effects = Bus(), Bus()
    for part in (clean_jump, first_four_takes, all_the_falls, three_worlds, title, reversi, dotio, i4sim, evo,
                 earlier_versions, thrown_away, jump_again, left_alone, sixth_take):
        part(music, effects)
    sound, over = mixed(music, effects)
    for key, distance in over.items():
        print(f"{key:18} {distance:5.1f} dB over the rest")
    save(sound, WORK / "mix.wav")


if __name__ == "__main__":
    main()
