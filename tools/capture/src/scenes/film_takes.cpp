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
            guess.step(Guess::speed(frame));
        guess.draw(stage.runtime(), Guess::with_room_for_letters);
    });
}

void chase(Stage &stage) {
    stage.film();
    Chase chase;
    std::vector<Vec2> player, ring;
    stage.record_drawn(Chase::pictures, [&](int frame) {
        if (frame == Chase::slowed_in)
            chase.can_be_hit();
        for (int step = 0; step < Stage::film_steps_per_frame; ++step)
            chase.step(Chase::speed(frame));
        player.push_back(chase.draw(stage.runtime(), Chase::seen_in(frame)));
        ring.push_back(chase.ring().value_or(nowhere));
    });
    write_places(stage, player);
    write_places(stage, ring, "ring.txt");
}

void closed_machine(Stage &stage) {
    stage.film();
    ClosedMachine floor;
    std::vector<Vec2> machine;
    stage.record_drawn(ClosedMachine::pictures, [&](int frame) {
        if (frame == ClosedMachine::plans_shown_in)
            floor.show_plans();
        if (frame == ClosedMachine::closes_in)
            floor.close();
        for (int step = 0; step < Stage::film_steps_per_frame; ++step)
            floor.step(ClosedMachine::speed(frame));
        machine.push_back(floor.draw(stage.runtime(), ClosedMachine::seen_in(frame)));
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
    stage.film();
    LeftAlone launcher;
    stage.record_drawn(LeftAlone::pictures, [&](int) {
        step_frame(launcher);
        launcher.draw(stage.runtime());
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
