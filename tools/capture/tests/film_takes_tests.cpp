#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "dotio/difficulty.h"
#include "i4sim/blueprint/blueprint.h"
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
    for (const auto &list : {capture::film_takes(), capture::film_worlds()}) {
        for (const auto &scene : list) {
            CAPTURE(scene.name);
            CHECK(scene.kind == capture::SceneKind::clip);
            CHECK(scene.gallery == capture::Gallery::film);
            CHECK(scene.width == 1920);
            CHECK(scene.height == 1080);
            names.push_back(scene.name);
        }
    }
    CHECK(names == std::vector<std::string_view>{
                       "film-dive-clip", "film-wrong-guess-clip", "film-chase-clip",
                       "film-closed-machine-clip", "film-hand-clip", "film-left-alone-clip",
                       "film-world-demo-clip", "film-world-dotio-clip", "film-world-i4sim-clip",
                       "film-world-reversi-clip", "film-world-evo-clip", "film-alone-evo-clip",
                       "film-alone-i4sim-clip", "film-alone-demo-clip"});
    const auto &all = capture::scenes();
    for (const auto &name : names)
        CHECK(std::ranges::count(all, name, &capture::Scene::name) == 1);
    CHECK_FALSE(capture::in_docs_media(capture::Gallery::film));
}

TEST_CASE(
    "the film's Reversi player leaves the line its opponent expected, for a better move, and the opponent "
    "takes the square it had expected him on (#644)") {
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
    CHECK(guess.table().match().moves().back() == expected[1]);
}

TEST_CASE("the film's enemy shoots nearly nine radii ahead of the player, in the game as it ships, and there "
          "the player runs into the shot, while he runs one way and no hunter is near (#644)") {
    using capture::Chase;
    struct Shot {
        std::size_t arrow;
        Vec2 at;
        bool flies, met;
    };
    Chase chase;
    auto &application = chase.application();
    auto &world = application.simulation();
    CHECK(world.difficulty_settings() == dotio::settings_for(dotio::Difficulty::hard));
    CHECK(world.enemy_tuning() == dotio::EnemyTuning{});
    const float radius = world.get_player().body.radius;
    const auto place = [&] { return world.get_player().body.position + world.world_offset(); };
    std::vector<Shot> shots;
    double seen = double(application.ticks_total());
    float farthest = -std::numeric_limits<float>::infinity(), turned_back = 0, lead = 0, missed_by = 0;
    int ahead = 0, shown_from = -1, lands_in = -1;
    bool hunted = false;
    std::vector<int> hits, fired;
    for (int picture = 0; picture < Chase::pictures; ++picture) {
        if (picture == Chase::slowed_in)
            chase.can_be_hit();
        for (int step = 0; step < Stage::film_steps_per_frame; ++step) {
            chase.step(Chase::speed(picture));
            const Vec2 here = place();
            farthest = std::max(farthest, here.x);
            turned_back = std::max(turned_back, farthest - here.x);
            for (const auto &aim : chase.aims())
                if (aim.shot_at > seen) {
                    shots.push_back({aim.arrow, aim.at, true, false});
                    fired.push_back(picture);
                    ahead += kinetra::distance(aim.at, here) > radius;
                }
            seen = double(application.ticks_total());
            for (const auto &moment : world.moments())
                if (moment.kind == dotio::MomentKind::player_hit)
                    hits.push_back(picture);
            std::size_t slot = 0;
            for (const auto &arrow : world.get_arrows()) {
                for (auto &shot : shots)
                    if (shot.arrow == slot && shot.flies && !arrow.is_active) {
                        shot.flies = false;
                        shot.met = kinetra::distance(shot.at, here) <= radius;
                    }
                ++slot;
            }
            for (const auto &enemy : world.get_enemies())
                hunted = hunted || (enemy.is_active && enemy.body.radius == dotio::Enemy::hunter_radius);
            if (chase.watched() && shown_from < 0) {
                shown_from = picture;
                lead = kinetra::distance(chase.watched()->at, here);
            }
            if (chase.watched() && !chase.watched_flies() && lands_in < 0) {
                lands_in = picture;
                missed_by = kinetra::distance(chase.watched()->at, here);
            }
        }
    }
    const auto met = std::ranges::count_if(shots, &Shot::met);
    INFO("lead ", lead / radius, " radii, missed by ", missed_by, ", back ", turned_back);
    CHECK(shown_from == Chase::shot_in);
    CHECK(lands_in == Chase::arrives_in);
    CHECK(lead > 8.5f * radius);
    CHECK(missed_by < radius / 2);
    CHECK(turned_back == 0);
    CHECK_FALSE(hunted);
    CHECK(world.reset_count() == 0);
    CHECK(hits == std::vector{Chase::arrives_in});
    CHECK(shots.size() == 7);
    CHECK(fired == std::vector{0, 4, 4, 13, 24, 28, 127});
    CHECK(ahead == 7);
    CHECK(met == 4);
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
    const auto shown = floor.at_its_door();
    REQUIRE(shown.size() == 1);
    const auto dock =
        floor.simulation().floor_plan().processing_goal(floor.simulation()
                                                            .production()
                                                            .producers()[capture::ClosedMachine::machine]
                                                            .definition.processing_position);
    const auto away = [&](std::size_t mover) { return kinetra::distance(movers[mover].body.position, dock); };
    const std::array before{away(driving[0]), away(driving[1])};
    floor.close();
    CHECK(floor.sent_away() == driving);
    REQUIRE(floor.given_up().size() == shown.size());
    CHECK(kinetra::distance(floor.given_up()[0].back(), dock) < 1);
    CHECK(kinetra::distance(floor.given_up()[0].front(), dock) == before[driving[0] == shown[0] ? 0 : 1]);
    run(0.1);
    for (const auto mover : driving) {
        const auto station = station_of(floor.simulation(), mover);
        REQUIRE(station);
        CHECK(*station != capture::ClosedMachine::machine);
    }
    float nearest = std::numeric_limits<float>::infinity();
    for (int part = 0; part < 28; ++part) {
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
