#include "capture/scenes/film_takes.h"

#include "capture/stage.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/view/motion.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace capture {
namespace {
using kinetra::Vec2;

constexpr Vec2 nowhere{-1, -1};

constexpr int film_frames(double seconds) {
    return static_cast<int>(seconds * Stage::film_fps);
}

template <class Take> void step_frame(Take &take) {
    for (int step = 0; step < Stage::film_steps_per_frame; ++step)
        take.step();
}

float share_of(int frame, int from, int to) {
    return kinetra::smoothstep(static_cast<float>(frame - from) / static_cast<float>(to - from));
}

void write_places(const Stage &stage, const std::vector<Vec2> &places, std::string_view file = "places.txt") {
    std::ofstream out(stage.clip_directory() / file);
    for (const auto &place : places)
        out << std::lround(place.x) << ' ' << std::lround(place.y) << '\n';
    if (!out.flush())
        throw std::runtime_error("The film's places are not written");
}

void dive(Stage &stage) {
    stage.film();
    Land land(Dive::lead_seconds, Dive::larger);
    land.dive_into(Dive::creature);
    stage.record_drawn(Dive::pictures, [&](int frame) {
        step_frame(land);
        const float share = share_of(frame, -Dive::begun_before, Dive::lands_at);
        land.draw(stage.runtime(), land.on_the_way_in(Dive::whole_land, share));
    });
}

void wrong_guess(Stage &stage) {
    stage.film();
    Guess guess;
    stage.record_drawn(film_frames(8), [&](int frame) {
        if (frame == Guess::unfolds_at)
            guess.unfold();
        if (frame == Guess::player_moves_at)
            guess.leave_the_line();
        for (int step = 0; step < Stage::film_steps_per_frame; ++step)
            guess.step(frame > Guess::player_moves_at ? Guess::slowed : 1);
        guess.draw(stage.runtime(), Guess::with_room_for_letters);
    });
}

void chase(Stage &stage) {
    constexpr int slowing = 6;
    stage.film();
    Chase chase;
    std::vector<Vec2> player, ring;
    stage.record_drawn(film_frames(8), [&](int frame) {
        if (frame == Chase::slows_at)
            chase.show_aim();
        const double speed =
            kinetra::lerp(1.0f, static_cast<float>(Chase::slowest),
                          share_of(frame, Chase::slows_at - slowing, Chase::slows_at + slowing));
        for (int step = 0; step < Stage::film_steps_per_frame; ++step)
            chase.step(speed);
        player.push_back(chase.draw(stage.runtime(), Chase::round_the_player));
        ring.push_back(chase.farthest_ring().value_or(nowhere));
    });
    write_places(stage, player);
    write_places(stage, ring, "ring.txt");
}

void closed_machine(Stage &stage) {
    constexpr int closes = film_frames(6), begins_to_move = closes + 5, there = closes + 50;
    constexpr double slow = 0.5;
    stage.film();
    ClosedMachine floor;
    std::vector<Vec2> machine;
    stage.record_drawn(film_frames(11), [&](int frame) {
        if (frame == closes)
            floor.close();
        for (int step = 0; step < Stage::film_steps_per_frame; ++step)
            floor.step(frame >= closes ? slow : 1);
        const float near = share_of(frame, begins_to_move, there);
        const auto &wide = ClosedMachine::around_the_machine, &close = ClosedMachine::where_one_turns;
        machine.push_back(
            floor.draw(stage.runtime(), {wide.view, kinetra::lerp(wide.middle, close.middle, near),
                                         kinetra::lerp(wide.world_high, close.world_high, near)}));
    });
    write_places(stage, machine);
}

void hand(Stage &stage) {
    stage.film();
    Hand hand;
    std::vector<Vec2> pointer, creature, hunger, hear;
    stage.record_drawn(Hand::pictures, [&](int frame) {
        hand.play(frame);
        hand.draw(stage.runtime());
        pointer.push_back(hand.pointer());
        creature.push_back(hand.creature());
        hunger.push_back(hand.land().brain_input(Hand::hunger).value_or(nowhere));
        hear.push_back(hand.land().brain_input(Hand::hear).value_or(nowhere));
    });
    write_places(stage, pointer);
    write_places(stage, creature, "creature.txt");
    write_places(stage, hunger, "hunger.txt");
    write_places(stage, hear, "hear.txt");
}

void left_alone(Stage &stage) {
    constexpr int pictures = film_frames(2.5);
    constexpr float from = 1.42f, until = 1.52f;
    stage.film();
    LeftAlone launcher;
    stage.record_drawn(pictures, [&](int frame) {
        step_frame(launcher);
        launcher.draw(stage.runtime(),
                      kinetra::lerp(from, until, static_cast<float>(frame) / static_cast<float>(pictures)));
    });
}

Scene take(std::string_view name, void (*script)(Stage &)) {
    return {name, SceneKind::clip, 1920, 1080, script, Gallery::film};
}
}

std::vector<Scene> film_takes() {
    return {take("film-dive-clip", dive),   take("film-wrong-guess-clip", wrong_guess),
            take("film-chase-clip", chase), take("film-closed-machine-clip", closed_machine),
            take("film-hand-clip", hand),   take("film-left-alone-clip", left_alone)};
}
}
