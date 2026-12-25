#include "dotio/simulation.h"
#include "dotio/testing/worlds.h"
#include "kinetra_lab/testing/test_support.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <vector>

using namespace dotio::testing;

namespace {
using kinetra::PassingEventKind;
using kinetra::PassingOutcome;
using kinetra::Vec2;

constexpr float arrival = 70;

struct Trip {
    int row, column, goal_row, goal_column;
};

struct Run : kinetra_lab::testing::PassingTally {
    std::size_t contact_updates{};
    std::vector<bool> arrived;
    bool all_arrived() const {
        return std::ranges::all_of(arrived, [](bool a) { return a; });
    }
};

struct Arena {
    std::unique_ptr<dotio::Simulation> world = walled_world();
    std::vector<Trip> trips;

    Arena(std::vector<Trip> enemy_trips, bool passing) : trips(std::move(enemy_trips)) {
        world->enemy_tuning().wander = dotio::WanderMode::path;
        world->set_passing(passing);
    }

    void carve(int row, int column, int last_row, int last_column) {
        dotio::testing::carve(world->grid(), row, column, last_row, last_column);
    }

    void wake() {
        for (std::size_t i = 0; i < trips.size(); ++i) {
            auto &enemy = dotio::testing::wake(*world, i, cell_center(trips[i].row, trips[i].column));
            enemy.route.follow(dotio::plan_route(world->grid(), enemy.body.position,
                                                 cell_center(trips[i].goal_row, trips[i].goal_column)));
            REQUIRE(enemy.route.following());
        }
    }

    template <typename Each> Run run(int updates, Each each) {
        Run result;
        result.arrived.assign(trips.size(), false);
        for (int update = 0; update < updates; ++update) {
            if (update % 3 == 2)
                decision_tick(*world);
            enemy_update(*world);
            for (const auto &event : world->passing_events())
                result.count(event);
            bool contact = false;
            for (std::size_t a = 0; a < trips.size(); ++a) {
                const auto &enemy = world->get_enemies()[a];
                if (kinetra::distance(enemy.body.position,
                                      cell_center(trips[a].goal_row, trips[a].goal_column)) < arrival)
                    result.arrived[a] = true;
                for (std::size_t b = a + 1; b < trips.size(); ++b) {
                    const auto &other = world->get_enemies()[b];
                    if (kinetra::distance(enemy.body.position, other.body.position) <
                        enemy.body.radius + other.body.radius + 0.5f)
                        contact = true;
                }
            }
            result.contact_updates += contact;
            each(*world, result);
        }
        return result;
    }
    Run run(int updates) {
        return run(updates, [](dotio::Simulation &, const Run &) {});
    }
};

void report(const Run &run) {
    MESSAGE("formed=" << run.formed << " crossings=" << run.crossings << " completed=" << run.completed
                      << " obstructed=" << run.obstructed << " other=" << run.other_ends
                      << " contact_updates=" << run.contact_updates);
}
}

TEST_CASE("two enemies head-on in an open room pass in agreed lanes and both arrive without contact") {
    Arena arena({{23, 14, 23, 46}, {23, 46, 23, 14}}, true);
    arena.carve(20, 10, 26, 50);
    arena.wake();
    const auto run = arena.run(2400);
    report(run);
    CHECK(run.formed == 1);
    CHECK(run.completed == 1);
    CHECK(run.all_arrived());
    CHECK(run.contact_updates == 0);
}

TEST_CASE("elites head-on in an open room keep their larger bodies apart as they pass (#479)") {
    for (const std::size_t elites : {1u, 2u}) {
        CAPTURE(elites);
        Arena arena({{23, 14, 23, 46}, {23, 46, 23, 14}}, true);
        arena.carve(10, 10, 36, 50);
        for (std::size_t i = 0; i < elites; ++i)
            arena.world->get_enemies()[i].set_elite(true);
        arena.wake();
        const auto run = arena.run(2400);
        CHECK(run.formed >= 1);
        CHECK(run.all_arrived());
        CHECK(run.contact_updates == 0);
    }
}

TEST_CASE("without passing the same two enemies run into each other") {
    Arena arena({{23, 14, 23, 46}, {23, 46, 23, 14}}, false);
    arena.carve(20, 10, 26, 50);
    arena.wake();
    const auto run = arena.run(2400);
    report(run);
    CHECK(run.formed == 0);
    CHECK(run.contact_updates > 0);
}

TEST_CASE("one enemy against two in a column plans to pass and every enemy arrives") {
    Arena arena({{23, 14, 23, 46}, {23, 44, 23, 12}, {23, 47, 23, 15}}, true);
    arena.carve(20, 10, 26, 50);
    arena.wake();
    const auto run = arena.run(2400);
    report(run);
    CHECK(run.formed >= 1);
    CHECK(run.all_arrived());
}

TEST_CASE("a frozen enemy on a lane ends the plan as obstructed and both enemies still arrive") {
    Arena arena({{23, 14, 23, 46}, {23, 46, 23, 14}}, true);
    arena.carve(20, 10, 26, 50);
    arena.wake();
    bool placed = false;
    const auto run = arena.run(2400, [&](dotio::Simulation &world, const Run &) {
        const auto plans = world.passing_plans();
        if (placed || plans.empty())
            return;
        auto &parked = world.get_enemies()[2];
        parked.body.position = plans.front().lanes[0].exit;
        parked.body.velocity = {};
        parked.is_active = true;
        parked.frozen = true;
        placed = true;
    });
    report(run);
    CHECK(placed);
    CHECK(run.obstructed >= 1);
    CHECK(run.all_arrived());
}

TEST_CASE("in a corridor one cell wide no plan fits and both enemies still get through") {
    Arena arena({{23, 14, 23, 46}, {23, 46, 23, 14}}, true);
    arena.carve(23, 10, 23, 50);
    arena.wake();
    const auto run = arena.run(2400);
    report(run);
    CHECK(run.formed == 0);
    CHECK(run.all_arrived());
}

TEST_CASE("PASSING runs at the debug menu's extreme movement tuning") {
    for (const float movement : {0.25f, dotio::max_movement_multiplier})
        for (const float force : {0.05f, dotio::max_state_force}) {
            CAPTURE(movement);
            CAPTURE(force);
            Arena arena({{23, 14, 23, 46}, {23, 46, 23, 14}}, true);
            arena.carve(20, 10, 26, 50);
            arena.wake();
            arena.world->settings().movement_multiplier = movement;
            auto &tuning = arena.world->enemy_tuning();
            tuning.wander_force = tuning.pursue_force = tuning.recover_force = force;
            CHECK_NOTHROW(arena.run(600));
        }
}

TEST_CASE("a recovering enemy and a pursuer head-on pass in agreed lanes and both arrive without contact" *
          doctest::test_suite("long")) {
    Arena arena({{23, 14, 23, 46}, {23, 46, 23, 14}}, true);
    arena.carve(20, 10, 26, 50);
    arena.wake();
    arena.world->settings().fire_interval_multiplier = 1000;
    auto &recovering = arena.world->get_enemies()[0];
    for (int arrow = 0; arrow < 9; ++arrow)
        recovering.weapon().fire();
    enter(recovering, AiState::recover);
    auto &pursuer = arena.world->get_enemies()[1];
    enter(pursuer, AiState::pursue);
    bool states_held = true;
    const auto run = arena.run(2400, [&](dotio::Simulation &world, const Run &) {
        states_held = states_held && state_of(world.get_enemies()[0]) == AiState::recover &&
                      state_of(world.get_enemies()[1]) == AiState::pursue;
    });
    report(run);
    CHECK(states_held);
    CHECK(run.formed == 1);
    CHECK(run.completed == 1);
    CHECK(run.all_arrived());
    CHECK(run.contact_updates == 0);
}

TEST_CASE("a slot refilled between two updates ends the plan of the enemy it held") {
    Arena arena({{23, 14, 23, 46}, {23, 46, 23, 14}}, true);
    arena.carve(20, 10, 26, 50);
    arena.wake();
    for (int update = 0; update < 1200 && arena.world->passing_plans().empty(); ++update)
        enemy_update(*arena.world);
    REQUIRE(arena.world->passing_plans().size() == 1);
    auto &slot = arena.world->get_enemies()[0];
    slot.is_active = false;
    slot.reset();
    slot.body.position = cell_center(21, 30);
    slot.body.velocity = {};
    slot.frozen = false;
    slot.route.follow(dotio::plan_route(arena.world->grid(), slot.body.position, cell_center(21, 31)));
    enemy_update(*arena.world);
    const auto events = arena.world->passing_events();
    CHECK(std::ranges::any_of(events, [](const kinetra::PassingEvent &event) {
        return event.kind == PassingEventKind::ended && event.outcome == PassingOutcome::cancelled &&
               event.movers[0] == 0;
    }));
    CHECK(arena.world->passing_plans().empty());
    CHECK_FALSE(slot.passing_target);
    CHECK_FALSE(arena.world->get_enemies()[1].passing_target);
}

TEST_CASE("the passing events are those of the last update, or of switching passing off") {
    Arena arena({{23, 14, 23, 46}, {23, 46, 23, 14}}, true);
    arena.carve(20, 10, 26, 50);
    arena.wake();
    for (int update = 0; update < 1200 && arena.world->passing_plans().empty(); ++update)
        enemy_update(*arena.world);
    REQUIRE(arena.world->passing_plans().size() == 1);
    const auto formed = arena.world->passing_events();
    REQUIRE(formed.size() == 1);
    CHECK(formed[0].kind == PassingEventKind::formed);
    enemy_update(*arena.world);
    CHECK(arena.world->passing_events().empty());
    arena.world->set_passing(false);
    const auto ended = arena.world->passing_events();
    REQUIRE(ended.size() == 1);
    CHECK(ended[0].kind == PassingEventKind::ended);
    CHECK(ended[0].outcome == PassingOutcome::cancelled);
    CHECK(arena.world->passing_plans().empty());
    enemy_update(*arena.world);
    CHECK(arena.world->passing_events().empty());
}

TEST_CASE("an enemy records what changed its velocity: its state or the passing approach") {
    Arena arena({{23, 14, 23, 46}, {23, 46, 23, 14}}, true);
    arena.carve(20, 10, 26, 50);
    arena.wake();
    std::array<Vec2, 2> before{};
    int state_updates = 0, passing_updates = 0;
    float fastest = 0;
    const auto run = arena.run(2400, [&](dotio::Simulation &world, const Run &) {
        for (std::size_t i = 0; i < 2; ++i) {
            auto &enemy = world.get_enemies()[i];
            CHECK(enemy.separation() == Vec2{});
            CHECK(kinetra::length(enemy.steering()) <= enemy.steering_limit() * 1.001f);
            const Vec2 expected = (before[i] + enemy.steering()) * (1 - enemy.get_friction());
            CHECK(kinetra::length(enemy.body.velocity - expected) < 1e-3f);
            before[i] = enemy.body.velocity;
            CHECK(enemy.steered_passing() == enemy.passing_target.has_value());
            (enemy.steered_passing() ? passing_updates : state_updates) +=
                kinetra::length(enemy.steering()) > 0;
            fastest = std::max(fastest, kinetra::length(enemy.body.velocity));
        }
    });
    REQUIRE(run.contact_updates == 0);
    CHECK(state_updates > 0);
    CHECK(passing_updates > 0);
    auto &enemy = arena.world->get_enemies()[0];
    const float top_speed = enemy.settling_speed(enemy.steering_limit());
    CHECK(enemy.steering_limit() == doctest::Approx(arena.world->enemy_tuning().wander_force *
                                                    arena.world->difficulty_settings().movement_multiplier));
    CHECK(top_speed == doctest::Approx(4 * enemy.steering_limit()));
    CHECK(fastest <= top_speed * 1.001f);
    CHECK(fastest > 0.9f * top_speed);
    arena.world->settings().movement_multiplier = 2.5f;
    CHECK(enemy.steering_limit() == doctest::Approx(2.5f * arena.world->enemy_tuning().wander_force));
}

TEST_CASE("an enemy records the push out of the neighbors it runs into") {
    Arena arena({{23, 14, 23, 46}, {23, 46, 23, 14}}, false);
    arena.carve(20, 10, 26, 50);
    arena.wake();
    int pushed_updates = 0;
    std::size_t contacts_before = 0;
    const auto run = arena.run(2400, [&](dotio::Simulation &world, const Run &result) {
        const bool touching = result.contact_updates > contacts_before;
        contacts_before = result.contact_updates;
        for (std::size_t i = 0; i < 2; ++i) {
            auto &enemy = world.get_enemies()[i];
            const auto &other = world.get_enemies()[1 - i];
            CHECK_FALSE(enemy.steered_passing());
            if (enemy.separation() == Vec2{})
                continue;
            ++pushed_updates;
            CHECK(touching);
            CHECK(kinetra::dot(enemy.separation(), enemy.body.position - other.body.position) > 0);
        }
    });
    REQUIRE(run.contact_updates > 0);
    CHECK(pushed_updates > 0);
    auto &enemy = arena.world->get_enemies()[0];
    enemy.reset();
    CHECK(enemy.steering() == Vec2{});
    CHECK(enemy.separation() == Vec2{});
    CHECK_FALSE(enemy.steered_passing());
}

TEST_CASE("every enemy records what it wanted, the cells it searched and the neighbors it touched" *
          doctest::test_suite("long")) {
    for (const bool passing : {false, true}) {
        CAPTURE(passing);
        Arena plain({{23, 14, 23, 46}, {23, 46, 23, 14}}, passing),
            aided({{23, 14, 23, 46}, {23, 46, 23, 14}}, passing);
        for (Arena *arena : {&plain, &aided}) {
            arena->carve(20, 10, 26, 50);
            arena->wake();
        }
        for (std::size_t i = 0; i < 2; ++i)
            aided.world->get_enemies()[i].aided = true;
        struct Seen {
            Vec2 position, wanted;
            std::size_t cells{}, contacts{};
        };
        std::vector<std::array<Seen, 2>> seen;
        plain.run(2400, [&](dotio::Simulation &world, const Run &) {
            auto &update = seen.emplace_back();
            for (std::size_t i = 0; i < 2; ++i) {
                const auto &enemy = world.get_enemies()[i];
                update[i] = {enemy.body.position, enemy.wanted(), enemy.sensed_cells().size(),
                             enemy.contacts().size()};
            }
        });
        int update = 0, touched = 0, wanting = 0;
        aided.run(2400, [&](dotio::Simulation &world, const Run &) {
            for (std::size_t i = 0; i < 2; ++i) {
                auto &enemy = world.get_enemies()[i];
                const auto &plain_enemy = seen[std::size_t(update)][i];
                REQUIRE(enemy.body.position == plain_enemy.position);
                CHECK(enemy.wanted() == plain_enemy.wanted);
                CHECK(enemy.sensed_cells().size() == plain_enemy.cells);
                CHECK(enemy.contacts().size() == plain_enemy.contacts);
                REQUIRE_FALSE(enemy.sensed_cells().empty());
                for (const auto &cell : enemy.sensed_cells()) {
                    const Vec2 center{(float(cell.column) + 0.5f) * dotio::Grid::cell_size,
                                      (float(cell.row) + 0.5f) * dotio::Grid::cell_size};
                    CHECK(std::abs(center.x - enemy.body.position.x) < 1.6f * dotio::Grid::cell_size);
                    CHECK(std::abs(center.y - enemy.body.position.y) < 1.6f * dotio::Grid::cell_size);
                }
                if (enemy.separation() != Vec2{}) {
                    CHECK_FALSE(enemy.contacts().empty());
                    ++touched;
                }
                if (enemy.steering() == Vec2{})
                    continue;
                ++wanting;
                if (enemy.steered_passing())
                    CHECK(kinetra::length(enemy.wanted()) <=
                          enemy.settling_speed(enemy.steering_limit()) * 1.001f);
                else
                    CHECK(kinetra::length(enemy.wanted()) ==
                          doctest::Approx(enemy.settling_speed(enemy.steering_limit())));
            }
            ++update;
        });
        CHECK(wanting > 0);
        if (!passing)
            CHECK(touched > 0);
    }
}
