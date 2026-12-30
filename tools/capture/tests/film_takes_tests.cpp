#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "dotio/ai/pursuit_search.h"
#include "dotio/navigation/grid.h"
#include "i4sim/blueprint/blueprint.h"
#include "reversi/opponents.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <optional>
#include <string_view>
#include <vector>

namespace {
using capture::Stage;
using kinetra::Vec2;

constexpr int steps_of(double seconds) {
    return static_cast<int>(seconds * Stage::steps_per_second);
}

template <class Condition> void step_until(capture::Guess &guess, const Condition &reached) {
    for (int step = 0; !reached(); ++step) {
        REQUIRE(step < steps_of(10));
        guess.step();
    }
}

kinetra::GameValue value_of(const reversi::Answer &answer, reversi::Move move) {
    const auto found = std::ranges::find(answer.values, move, [](const auto &scored) { return scored.move; });
    REQUIRE(found != answer.values.end());
    return found->value;
}

float gap(const i4sim::Mover &a, const i4sim::Mover &b) {
    const Vec2 apart = a.body.position - b.body.position, reach = a.body.half_extents + b.body.half_extents;
    return std::max(std::abs(apart.x) - reach.x, std::abs(apart.y) - reach.y);
}

std::optional<std::size_t> station_of(const i4sim::Simulation &simulation, std::size_t mover) {
    for (const auto &product : simulation.production().products())
        if (product.mover == mover)
            return product.producer;
    return std::nullopt;
}
}

TEST_CASE("the film's takes are wide clips of the film's own gallery (#644)") {
    std::vector<std::string_view> names;
    for (const auto &scene : capture::film_takes()) {
        CAPTURE(scene.name);
        CHECK(scene.kind == capture::SceneKind::clip);
        CHECK(scene.gallery == capture::Gallery::film);
        CHECK(scene.width == 1920);
        CHECK(scene.height == 1080);
        names.push_back(scene.name);
    }
    CHECK(names == std::vector<std::string_view>{"film-wrong-guess-clip", "film-chase-clip",
                                                 "film-closed-machine-clip"});
}

TEST_CASE("the film's Reversi player leaves the line its opponent expected, for a better move (#644)") {
    capture::Guess guess;
    CHECK_THROWS(guess.unfold());
    step_until(guess, [&] {
        return guess.table().match().moves().size() == capture::Guess::moves_before + 1 &&
               guess.table().stage() == reversi::Stage::choosing;
    });
    const auto expected = guess.expected();
    REQUIRE(expected.size() >= 4);
    CHECK(expected.front() == guess.table().match().moves().back());
    const auto played = guess.better_move();
    CHECK(std::ranges::find(expected, played) == expected.end());
    const auto judged = reversi::answer(reversi::Opponent::solver, guess.table().match().position(), 0);
    const auto better =
                   reversi::value_for(guess.table().match().position().to_move, value_of(judged, played)),
               guessed = reversi::value_for(guess.table().match().position().to_move,
                                            value_of(judged, expected[1]));
    CHECK(better > guessed);

    guess.unfold();
    guess.unfold();
    guess.leave_the_line();
    CHECK(guess.table().match().moves().back() == played);
    const auto after = guess.table().match().moves().size();
    step_until(guess, [&] { return guess.table().match().moves().size() == after + 1; });
    CHECK(guess.table().match().moves().back() != expected[2]);
}

TEST_CASE("the film's pursuers plan together, mostly guess the player's next cell, and one cuts him off "
          "(#644)") {
    struct Goal {
        std::size_t slot{};
        dotio::math::GridEntry cell;
        int set{};
        bool far_off{};
        std::optional<int> reached;
    };
    capture::Chase chase;
    chase.show_plan();
    auto &world = chase.application().simulation();
    const auto player = [&] { return world.absolute_cell(world.get_player().body.position); };
    std::optional<dotio::math::GridEntry> guess;
    std::map<std::size_t, dotio::math::GridEntry> newest;
    std::vector<Goal> goals;
    auto here = player();
    int together = 0, guessed = 0, right = 0, longest_wait = 0;
    const int steps = steps_of(15);
    for (int step = 0; step < steps; ++step) {
        chase.step();
        const auto plan = world.expected_pursuit();
        together += plan && plan->pursuers.size() >= 3;
        for (std::size_t slot = 0; slot < world.get_enemies().get_size(); ++slot) {
            const auto &enemy = world.get_enemies()[slot];
            if (!enemy.is_active || enemy.hunter() || !enemy.pursuit_goal)
                continue;
            const auto cell = world.absolute_cell(*enemy.pursuit_goal);
            if (const auto known = newest.find(slot); known != newest.end() && known->second == cell)
                continue;
            newest.insert_or_assign(slot, cell);
            const float away = kinetra::distance(*enemy.pursuit_goal, world.get_player().body.position);
            goals.push_back({slot, cell, step, away > 3 * dotio::Grid::cell_size, std::nullopt});
        }
        const auto now = player();
        for (auto &goal : goals) {
            const auto &enemy = world.get_enemies()[goal.slot];
            if (!goal.reached && enemy.is_active && world.absolute_cell(enemy.body.position) == goal.cell)
                goal.reached = step;
            if (goal.far_off && goal.reached && goal.cell == now && step - goal.set <= steps_of(4))
                longest_wait = std::max(longest_wait, step - *goal.reached);
        }
        if (now != here) {
            guessed += guess.has_value();
            right += guess == now;
            here = now;
            guess.reset();
        }
        if (!guess && plan && plan->player.size() > 1 && world.absolute_cell(plan->player.front().at) == here)
            guess = world.absolute_cell(plan->player[1].at);
    }
    INFO("together ", together, " of ", steps, ", right ", right, " of ", guessed, ", goals ", goals.size(),
         ", longest wait ", longest_wait);
    CHECK(world.reset_count() == 0);
    CHECK(3 * together > 2 * steps);
    CHECK(guessed > 10);
    CHECK(2 * right > guessed);
    CHECK(longest_wait > steps_of(0.5));
}

TEST_CASE("the film's floor has twenty-nine robots that never touch, and two of them turn away from the "
          "closed machine at once (#644)") {
    capture::ClosedMachine floor;
    const auto &movers = floor.simulation().fleet().movers;
    float closest = std::numeric_limits<float>::infinity();
    bool touched = false;
    const auto run = [&](double seconds) {
        for (int step = 0; step < steps_of(seconds); ++step) {
            floor.step();
            for (std::size_t a = 0; a < movers.size(); ++a) {
                touched = touched || movers[a].contacting || movers[a].collision_ticks > 0;
                for (std::size_t b = a + 1; b < movers.size(); ++b)
                    closest = std::min(closest, gap(movers[a], movers[b]));
            }
        }
    };
    CHECK(movers.size() == 29);
    run(6);
    const auto driving = floor.on_the_way();
    CHECK(driving.size() == 2);
    floor.close();
    CHECK(floor.sent_away() == driving);
    run(0.1);
    for (const auto mover : driving) {
        const auto station = station_of(floor.simulation(), mover);
        REQUIRE(station);
        CHECK(*station != capture::ClosedMachine::machine);
    }
    run(13.9);
    INFO("closest ", closest);
    CHECK_FALSE(touched);
    CHECK(closest > 0);
    CHECK(floor.simulation().production().producers()[capture::ClosedMachine::machine].blocked);
}

TEST_CASE("the numbers on the film's robots change nothing in how the floor runs (#644)") {
    capture::ClosedMachine floor;
    i4sim::FactoryController named(capture::capture_seed, true, capture::i4sim_updates_per_second);
    REQUIRE(named.run(
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / capture::i4sim_capture_blueprint)));
    kinetra::Camera2D camera;
    while (named.simulation().ticks() < floor.simulation().ticks())
        named.run_frame(Stage::step_seconds, {}, camera, {.pointer_captured = false, .debug_mode = true});
    REQUIRE(named.simulation().ticks() == floor.simulation().ticks());
    const auto &shown = floor.simulation().fleet().movers, &own = named.simulation().fleet().movers;
    REQUIRE(shown.size() == own.size());
    for (std::size_t at = 0; at < shown.size(); ++at)
        CHECK(shown[at].body.position == own[at].body.position);
}
