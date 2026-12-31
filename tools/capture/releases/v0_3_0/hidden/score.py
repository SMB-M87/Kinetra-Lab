from __future__ import annotations

import numpy as np

from . import rhythm, timeline
from .footage import WORK
from .instruments import (RATE, bass, bell, broken, bullet, crash, disc, fire, hat, kick, machine_hum, machine_stops,
                          pad, pluck, power_chord, snare, tape_rewind, thud, tick, wheels, whoosh)
from .mixer import Bus, mixed, save
from .timeline import FALLS, SECONDS, SHOTS, SHOTS_FIRED, at, ends, spoken, when

FRAME = 1 / timeline.RATE
CHORDS = ((57, 60, 64, 71), (57, 60, 65, 72), (55, 60, 64, 72), (55, 59, 62, 71))
ROOTS = (45, 41, 48, 43)
LAST_CHORD = (57, 64, 69, 76)
MOTIF = (0, 2, 1, 2, 0, 2, 1, 3)
OCTAVE = 12
JOINED, RINGS_ON = 0.25, 0.3
LINE = {line.key: line for line in timeline.LINES}


def higher(notes: tuple[int, ...], by: int) -> tuple[int, ...]:
    return tuple(note + by for note in notes)


def play_chord(music: Bus, chord: rhythm.Chord, lift: int) -> None:
    lands = chord.part.lands and chord.place == 0
    if "pad" in chord.part.layers:
        notes = LAST_CHORD if lands else CHORDS[chord.place % len(CHORDS)]
        music.play(pad(higher(notes, lift), chord.seconds + JOINED, JOINED, JOINED), chord.at, 0.75)
    if lands:
        music.play(crash(), chord.at, 0.6)
        music.play(kick(), chord.at, 0.7)
        music.play(power_chord(45 + lift, min(2.6, chord.seconds)), chord.at, 0.28)


def play_drums(music: Bus, beat: rhythm.Beat, long: float) -> None:
    music.play(kick() if beat.place % 2 == 0 else snare(), beat.at, 0.85)
    if beat.place % 2 == 0:
        music.play(kick(), beat.at + long / 2, 0.45)
    for half in (0, 1):
        music.play(hat(), beat.at + half * long / 2, 0.5, 0.3)


def play_beat(music: Bus, beat: rhythm.Beat, long: float, lift: int) -> None:
    layers, bar = beat.part.layers, beat.place // rhythm.BAR
    root, chord = ROOTS[bar % len(ROOTS)] + lift, higher(CHORDS[bar % len(CHORDS)], lift + OCTAVE)
    if "drums" in layers:
        play_drums(music, beat, long)
    else:
        music.play(kick(), beat.at, 0.42 if beat.place % 2 == 0 else 0.2)
        music.play(hat(0.03), beat.at + long / 2, 0.22, 0.3)
    if "hats" in layers:
        music.play(hat(), beat.at, 0.35, -0.3)
    if "bass" in layers:
        gain = 0.55 if "drums" in layers else 0.36
        for half in (0, 1):
            music.play(bass(root - OCTAVE, long / 2 * 0.95), beat.at + half * long / 2, gain)
    if "guitar" in layers:
        music.play(power_chord(root, long * 0.98), beat.at, 0.42, -0.25)
        music.play(power_chord(root + OCTAVE, long / 2, mute=True), beat.at + long / 2, 0.22, 0.35)
    if layers & {"motif", "quick"}:
        parts = 2 if "quick" in layers and not beat.under_the_voice else 1
        for part in range(parts):
            place = beat.place * parts + part
            note = chord[MOTIF[place % len(MOTIF)]]
            music.play(pluck(note, 0.8, 0.4), beat.at + part * long / parts, 0.28, (-1) ** place * 0.35)
            if not beat.under_the_voice:
                music.play(pluck(note + OCTAVE, 0.6, 0.5), beat.at + part * long / parts, 0.12, (-1) ** place * -0.35)


def slowed_to_a_stop(music: Bus, stop: float) -> None:
    first, last = int((stop - 0.18) * RATE), int((stop + 0.35) * RATE)
    played = music.sound[first:last].copy()
    size = len(played)
    needle = np.cumsum(np.linspace(1, 0, size) ** 1.1)
    for channel in (0, 1):
        heard = np.interp(needle, np.arange(size), played[:, channel])
        music.sound[first:last, channel] = heard * np.minimum(1, np.linspace(3, 0, size))
    music.sound[last:] = 0


def played(piece: rhythm.Piece) -> Bus:
    long, (_, end) = piece.act.beat * FRAME, timeline.span(piece.act)
    before, after = Bus(SECONDS + 1), Bus(SECONDS + 1)
    for beat in rhythm.beats(piece):
        play_beat(before if beat.at < piece.stop[0] else after, beat, long, piece.lift)
    for chord in rhythm.chords(piece):
        play_chord(before if chord.at < piece.stop[0] else after, chord, piece.lift)
    if piece.stop[0] < end:
        slowed_to_a_stop(before, piece.stop[0])
    before.add(after)
    before.fade_out(end, end + RINGS_ON)
    return before


def clean_jump(music: Bus, effects: Bus) -> None:
    effects.play(whoosh(1.4, 700, 5000), 0.8, 0.3)
    effects.play(tape_rewind(), ends("freeze") - 0.45)
    begin, hit = at("take-4"), at("take-4", SHOTS["take-4"].hit * FRAME)
    effects.play(tick(1800, 0.03, 160), begin, 0.5)
    effects.play(thud(), hit)


def all_the_falls(_: Bus, effects: Bus) -> None:
    for fall in range(1, 5):
        effects.play(thud(), at(f"fall-{fall}", SHOTS[f"fall-{fall}"].hit * FRAME), 0.6)
    for place in range(len(FALLS)):
        shown, side = at("grid", place * timeline.GRID_FULL / (len(FALLS) - 1) * FRAME), (place % 7 - 3) * 0.25
        effects.play(tick(900 + 22 * place), shown, 0.33, side)
        effects.play(thud(), shown + 0.35, 0.16, side)
    for place, late in enumerate((0, 0.09, 0.17, 0.3, 0.42)):
        effects.play(thud(), at("six", SHOTS["six"].hit * FRAME + 0.017 + late), 0.75, (place - 2) * 0.2)


def bells(music: Bus, begin: float) -> None:
    for place, note in enumerate((69, 76, 72, 81)):
        music.play(pluck(note, 1.2, 0.5), begin + place * 0.24, 0.5, (-1) ** place * 0.3)
    music.play(bell(88), begin + 0.95, 0.4)


def title(music: Bus, effects: Bus) -> None:
    effects.play(whoosh(0.5, 800, 6000), at("title") - 0.45, 0.6)
    bells(music, at("title", timeline.TITLE_BELLS))


def reversi(_: Bus, effects: Bus) -> None:
    effects.play(disc(), when("your-turn", timeline.WHITE_DISC_LANDS), 0.9)
    effects.play(tick(1320, 0.12, 40), when("first-guess", timeline.FIRST_GUESS_SHOWN), 0.35)
    effects.play(tick(1100, 0.12, 40), when("second-guess", timeline.SECOND_GUESS_SHOWN), 0.35)
    effects.play(disc(), when("wrong-guess", timeline.PLAYER_DISC_LANDS), 1.2)
    effects.play(disc(), when("wrong-guess", timeline.PLAYER_DISC_LANDS) + 0.3, 0.3, 0.2)
    effects.play(disc(), when("wrong-guess", timeline.WHITE_ANSWERS), 0.4, -0.2)


def dotio(_: Bus, effects: Bus) -> None:
    for shot, slowed, gain in (("chase", False, 0.42), ("aim", True, 0.30)):
        for picture in SHOTS_FIRED[shot]:
            effects.play(bullet(slowed), when(shot, picture), gain, 0.3)


def i4sim(music: Bus, effects: Bus) -> None:
    begin, stop = at("floor"), when("closed", timeline.MACHINE_CLOSES)
    effects.play(machine_hum(stop - begin), begin)
    effects.play(machine_stops(), stop, 0.8, -0.5)
    for late in (0.10, 0.24):
        effects.play(tick(1500, 0.08, 60), stop + late, 0.22, 0.2)
    music.play(bell(91), spoken(LINE["sorry"])[1] + 0.1, 0.16)


def evo(_: Bus, effects: Bus) -> None:
    effects.play(fire(ends("night") - at("night")), at("night"), 0.5)
    effects.play(tick(1500, 0.06, 70), when("night", timeline.HAND_OPENS), 0.35, 0.2)
    effects.play(tick(1800, 0.05, 80), when("night", timeline.HAND_CHANGES), 0.3, 0.2)
    effects.play(tick(900, 0.08, 60), when("night", timeline.HAND_LETS_GO), 0.3, 0.2)


def jump_again(_: Bus, effects: Bus) -> None:
    begin, leaves = at("whole-jump"), when("whole-jump", timeline.JUMP_LEAVES)
    lands = begin + SHOTS["whole-jump"].hit * FRAME
    effects.play(wheels(leaves - begin), begin, 0.5)
    effects.play(tick(420, 0.08, 50), leaves, 0.8)
    effects.play(whoosh(lands - leaves, 700, 3000), leaves, 0.3)
    effects.play(kick(), lands, 0.9)
    effects.play(wheels(ends("whole-jump") - lands), lands, 0.5)


def left_alone(music: Bus, effects: Bus) -> None:
    bells(music, at("end-card", 0.6))
    begin, hit = at("take-6"), at("take-6", SHOTS["take-6"].hit * FRAME)
    effects.play(tick(1800, 0.03, 160), begin, 0.5)
    effects.play(wheels(hit - begin), begin, 0.55)
    effects.play(thud(), hit, 1.1)
    effects.play(broken(0.06), at("black"), 0.3)
    music.play(bass(33, 0.7), at("black"), 0.4)
    music.play(bell(81), at("black"), 0.4)
    music.fade_out(SECONDS - 0.2, SECONDS)


def main() -> None:
    music, effects = Bus(), Bus()
    for piece in rhythm.PIECES:
        music.add(played(piece))
    for part in (clean_jump, all_the_falls, title, reversi, dotio, i4sim, evo, jump_again, left_alone):
        part(music, effects)
    sound, over = mixed(music, effects)
    for key, distance in over.items():
        print(f"{key:18} {distance:5.1f} dB over the rest")
    save(sound, WORK / "mix.wav")


if __name__ == "__main__":
    main()
