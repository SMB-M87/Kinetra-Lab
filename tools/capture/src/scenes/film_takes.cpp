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
    constexpr Vec2 nowhere{-1, -1};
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

struct PointerRest {
    int frame;
    Vec2 place;
};

void night(Stage &stage) {
    constexpr int at_the_creature = 38, hand_opens = 42, on_food = 58, on_move = 74, leaves = 102,
                  let_go = 116, gone = 132;
    constexpr Vec2 comes_from{1980, 1130}, open_ground{1500, 985};
    stage.film();
    Night night;
    std::vector<Vec2> pointer;
    const auto way = [&](int frame) {
        const auto line = [&](std::string_view card) {
            const auto place = night.on_hand(card);
            if (!place)
                throw std::logic_error("The film's hand is not open");
            return *place;
        };
        const auto between = [&](Vec2 from, Vec2 to, int begin, int end) {
            return kinetra::lerp(from, to, share_of(frame, begin, end));
        };
        if (frame < hand_opens)
            return between(comes_from, night.creature(), 12, at_the_creature);
        if (frame <= hand_opens + 4)
            return pointer.back();
        if (frame <= on_food)
            return between(pointer.at(hand_opens), line("evo.hand.food"), hand_opens + 4, on_food);
        if (frame <= leaves)
            return between(line("evo.hand.food"), line("evo.hand.move"), on_food + 6, on_move);
        if (frame <= let_go)
            return between(pointer.at(leaves), open_ground, leaves, let_go);
        return between(open_ground, comes_from, let_go, gone);
    };
    stage.record_drawn(film_frames(6), [&](int frame) {
        pointer.push_back(way(frame));
        night.point_at(pointer.back());
        if (frame == hand_opens)
            night.open_hand();
        if (frame == let_go)
            night.withdraw_hand();
        step_frame(night);
        night.draw(stage.runtime());
    });
    if (night.world().tally().touched())
        throw std::logic_error("The film's hand touched the world it says it leaves alone");
    write_places(stage, pointer);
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
            take("film-night-clip", night), take("film-left-alone-clip", left_alone)};
}
}
