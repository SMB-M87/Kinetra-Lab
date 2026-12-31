#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "dotio/difficulty.h"
#include "i4sim/blueprint/blueprint.h"
#include "launcher/attract.h"
#include "reversi/opponents.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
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
                                                 "film-closed-machine-clip", "film-night-clip",
                                                 "film-left-alone-clip"});
    const auto &all = capture::scenes();
    for (const auto &name : names)
        CHECK(std::ranges::count(all, name, &capture::Scene::name) == 1);
    CHECK_FALSE(capture::in_docs_media(capture::Gallery::film));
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
    const auto judged = reversi::answer(reversi::Opponent::solver, guess.table().match().position(), 0);
    const auto played = judged.move;
    CHECK(std::ranges::find(expected, played) == expected.end());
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

TEST_CASE("the film's enemies shoot at where the player will be, in the game as it ships, and there he is, "
          "while he runs one way (#644)") {
    struct Shot {
        capture::Chase::Aim aim;
        Vec2 stood;
        float nearest;
        bool slowed;
    };
    constexpr int shown_from = 8 * Stage::film_steps_per_frame,
                  slows_at = capture::Chase::slows_at * Stage::film_steps_per_frame,
                  shown_until = slows_at +
                                static_cast<int>(112 * Stage::film_steps_per_frame * capture::Chase::slowest);
    capture::Chase chase;
    auto &application = chase.application();
    auto &world = application.simulation();
    CHECK(world.difficulty_settings() == dotio::settings_for(dotio::Difficulty::hard));
    CHECK(world.enemy_tuning() == dotio::EnemyTuning{});
    const auto place = [&] { return world.get_player().body.position + world.world_offset(); };
    std::vector<Shot> shots;
    double seen = double(application.ticks_total());
    float farthest = -std::numeric_limits<float>::infinity(), turned_back = 0;
    for (int step = 0; step < shown_until + steps_of(1); ++step) {
        chase.step();
        const Vec2 here = place();
        const double now = double(application.ticks_total());
        const bool shown = step >= shown_from && step < shown_until;
        if (shown) {
            farthest = std::max(farthest, here.x);
            turned_back = std::max(turned_back, farthest - here.x);
        }
        for (const auto &aim : chase.aims())
            if (aim.shot_at > seen && shown)
                shots.push_back({aim, here, kinetra::distance(aim.at, here), step >= slows_at});
        seen = now;
        for (auto &shot : shots)
            if (now <= shot.aim.arrives + 1)
                shot.nearest = std::min(shot.nearest, kinetra::distance(shot.aim.at, here));
    }
    const float radius = world.get_player().body.radius;
    const double slow_part_ends = double(application.ticks_total()) - steps_of(1);
    int ahead = 0, met = 0, seen_to_arrive = 0;
    for (const auto &shot : shots) {
        const float lead = kinetra::distance(shot.aim.at, shot.stood);
        ahead += lead > radius;
        met += shot.nearest <= radius;
        seen_to_arrive += shot.slowed && lead > 5 * radius && shot.nearest < radius / 2 &&
                          shot.aim.arrives < slow_part_ends;
    }
    INFO("shots ", shots.size(), ", ahead ", ahead, ", met ", met, ", seen to arrive ", seen_to_arrive);
    CHECK(world.reset_count() == 0);
    CHECK(turned_back < 1);
    CHECK(shots.size() > 15);
    CHECK(10 * ahead > 9 * int(shots.size()));
    CHECK(3 * met > 2 * int(shots.size()));
    CHECK(seen_to_arrive >= 1);
}

TEST_CASE("the film's floor has twenty-nine robots that never touch, and two of them turn away from the "
          "closed machine at once, and none visits it while the film looks (#644)") {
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
    REQUIRE(driving.size() == 2);
    const auto dock =
        floor.simulation().floor_plan().processing_goal(floor.simulation()
                                                            .production()
                                                            .producers()[capture::ClosedMachine::machine]
                                                            .definition.processing_position);
    const auto away = [&](std::size_t mover) { return kinetra::distance(movers[mover].body.position, dock); };
    const std::array before{away(driving[0]), away(driving[1])};
    floor.close();
    CHECK(floor.sent_away() == driving);
    run(0.1);
    for (const auto mover : driving) {
        const auto station = station_of(floor.simulation(), mover);
        REQUIRE(station);
        CHECK(*station != capture::ClosedMachine::machine);
    }
    float nearest = std::numeric_limits<float>::infinity();
    for (int part = 0; part < 24; ++part) {
        run(0.1);
        for (std::size_t mover = 0; mover < movers.size(); ++mover)
            nearest = std::min(nearest, away(mover));
    }
    CHECK(away(driving[0]) > before[0] + 300);
    CHECK(away(driving[1]) > before[1] + 300);
    CHECK(nearest > 240);
    INFO("closest ", closest);
    CHECK_FALSE(touched);
    CHECK(closest > 0);
    CHECK(floor.simulation().production().producers()[capture::ClosedMachine::machine].blocked);
}

TEST_CASE("the numbers on the film's robots change nothing in how the floor runs (#644)") {
    const auto named =
        i4sim::load_blueprint(i4sim::default_blueprint_directory() / capture::i4sim_capture_blueprint);
    const auto run = [](const i4sim::Blueprint &blueprint) {
        i4sim::FactoryController controller(capture::ClosedMachine::seed, true,
                                            capture::i4sim_updates_per_second);
        REQUIRE(controller.run(blueprint));
        kinetra::Camera2D camera;
        std::vector<Vec2> places;
        for (int step = 0; step < steps_of(10); ++step)
            controller.run_frame(Stage::step_seconds, {}, camera,
                                 {.pointer_captured = false, .debug_mode = true});
        for (const auto &mover : controller.simulation().fleet().movers)
            places.push_back(mover.body.position);
        return places;
    };
    CHECK(run(capture::numbered_floor()) == run(named));
}

TEST_CASE("the film's hand opens over a creature by the fire in a crowded camp, withdraws, and has changed "
          "nothing (#644)") {
    capture::Night night;
    const auto &world = night.world();
    CHECK(world.night());
    const auto round_the_fire = [&] {
        std::ptrdiff_t most = 0;
        for (const auto &camp : world.camps())
            if (camp.fire && kinetra::distance(camp.center, capture::Night::round_the_fire.middle) <
                                 world.settings().fire_glow)
                most = std::max(most, std::ranges::count_if(world.creatures(), [&](const auto &creature) {
                                    return kinetra::distance(creature.position, camp.center) < 8;
                                }));
        return most;
    };
    CHECK(round_the_fire() >= 12);
    CHECK_FALSE(night.on_hand("evo.hand.food"));
    night.point_at(night.creature());
    night.step();
    night.open_hand();
    night.step();
    night.step();
    CHECK(night.on_hand("evo.hand.food"));
    const auto move = night.on_hand("evo.hand.move");
    REQUIRE(move);
    night.point_at(*move);
    for (int step = 0; step < steps_of(0.5); ++step)
        night.step();
    CHECK(night.on_hand("evo.hand.move"));
    night.point_at({1500, 985});
    night.step();
    night.withdraw_hand();
    night.step();
    night.step();
    CHECK_FALSE(night.on_hand("evo.hand.food"));
    CHECK_FALSE(night.on_hand("evo.hand.move"));
    CHECK_FALSE(world.tally().touched());
    CHECK(world.night());
    CHECK(round_the_fire() >= 12);
}

TEST_CASE("the film's launcher rests for a minute, then plays Demo and after it Dotio (#644)") {
    capture::LeftAlone launcher;
    for (int step = 1; step < steps_of(59.5); ++step)
        launcher.step();
    CHECK_FALSE(launcher.attract().scene());
    launcher.wait_for(0);
    CHECK(dynamic_cast<launcher::PlayedDotio *>(launcher.attract().session()) == nullptr);
    launcher.wait_for(1);
    CHECK(dynamic_cast<launcher::PlayedDotio *>(launcher.attract().session()) != nullptr);
}
