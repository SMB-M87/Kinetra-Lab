#include "dotio/ai/pursuit_search.h"
#include "dotio/application.h"
#include "dotio/entities/crates.h"
#include "dotio/entities/hunts.h"
#include "dotio/entities/pickups.h"
#include "dotio/moments.h"
#include "dotio/navigation/route.h"
#include "dotio/simulation.h"
#include "dotio/testing/worlds.h"

#include <kinetra/simulation/distance_field.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <tuple>
#include <utility>
#include <vector>

using namespace dotio;
using dotio::testing::cell_center;
using kinetra::Vec2;

namespace {
constexpr Vec2 desktop{640, 360}, phone{195, 422};
constexpr float never = 1e9f;
constexpr int a_minute = 60 * 60;

void stream(Simulation &world, float seconds, Vec2 half = desktop) {
    world.stream_enemies(world.get_player().body.position, half, half * 9, half * 12.5f, seconds);
}

int hunters(Simulation &world) {
    int count = 0;
    for (const auto &enemy : world.get_enemies())
        count += enemy.hunter();
    return count;
}

int calls(const Simulation &world) {
    return int(std::ranges::count(world.moments(), MomentKind::hunter_called, &Moment::kind));
}

std::unique_ptr<Simulation> seeded(std::uint32_t seed = 42, Difficulty difficulty = Difficulty::hard) {
    auto world = std::make_unique<Simulation>();
    world->initialize(seed, difficulty);
    return world;
}

void quiet(Simulation &world) {
    for (auto &enemy : world.get_enemies())
        enemy.is_active = false;
}

Enemy &hunted(Simulation &world, Vec2 from) {
    auto &hunter = testing::send_hunter(world, from);
    for (auto &enemy : world.get_enemies())
        if (&enemy != &hunter)
            enemy.is_active = false;
    return hunter;
}

std::unique_ptr<Simulation> arena(std::uint32_t seed = 42) {
    auto world = seeded(seed);
    hunted(*world, world->get_player().body.position);
    world->grid().fill(1);
    return world;
}

void hit(Simulation &world, const Enemy &enemy) {
    world.add_bolt(enemy.body.position - Vec2{1, 0}, {1, 0});
    world.update_bolts(1);
}

void fell(Simulation &world) {
    world.hunter()->hits_remaining = 1;
    hit(world, *world.hunter());
    REQUIRE_FALSE(world.hunter());
}

struct Times {
    double called{}, came{};
};
Times next_hunter(Simulation &world, float step) {
    Times times;
    world.clear_moments();
    while (!world.hunts().call()) {
        CHECK(hunters(world) == 0);
        stream(world, step);
        quiet(world);
    }
    times.called = world.survival_seconds();
    CHECK(calls(world) == 1);
    while (!world.hunter()) {
        CHECK(world.hunts().call().has_value());
        CHECK(hunters(world) == 0);
        stream(world, step);
        if (!world.hunter())
            quiet(world);
    }
    CHECK(calls(world) == 1);
    CHECK_FALSE(world.hunts().call());
    times.came = world.survival_seconds();
    return times;
}

void live(Simulation &world, int ticks, int from = 0) {
    for (int tick = from; tick < from + ticks; ++tick) {
        if (tick % 3 == 0) {
            world.hunter()->target = world.get_player().body.position;
            testing::decision_tick(world);
        }
        testing::enemy_update(world);
        world.update_objects(1);
        world.update_arrows(1, true);
    }
}
}

TEST_CASE("the first hunter comes after its time, the next its time after the last one fell (#479)") {
    using Seconds = std::pair<float, float>;
    const std::array<Seconds, difficulty_count> wanted{{{360, 300}, {300, 300}, {180, 180}, {120, 180}}};
    constexpr float step = 0.25f;
    for (std::size_t i = 0; i < difficulty_count; ++i) {
        const auto [first, later] = wanted[i];
        CAPTURE(difficulty_presets[i].name);
        CHECK(difficulty_presets[i].first_hunter_seconds == first);
        CHECK(difficulty_presets[i].later_hunter_seconds == later);
        auto world = seeded(42, static_cast<Difficulty>(i));
        const auto one = next_hunter(*world, step);
        CHECK(one.called == doctest::Approx(first - 12));
        CHECK(one.came == doctest::Approx(first));
        for (int second = 0; second < 100; ++second)
            stream(*world, 1);
        const double fall = world->survival_seconds();
        CHECK(fall == doctest::Approx(first + 100));
        fell(*world);
        const auto two = next_hunter(*world, step);
        CHECK(two.called == doctest::Approx(fall + later - 12).epsilon(0.001));
        CHECK(two.came == doctest::Approx(fall + later).epsilon(0.001));
        world->reset();
        CHECK(hunters(*world) == 0);
        CHECK_FALSE(world->hunts().call());
        CHECK(next_hunter(*world, step).came == doctest::Approx(first));
    }
}

TEST_CASE("one hunter lives at a time, and none is announced while it lives (#479)") {
    auto world = seeded();
    next_hunter(*world, 0.5f);
    const auto *hunter = world->hunter();
    const auto generation = hunter->generation();
    for (int second = 0; second < 1800; ++second) {
        stream(*world, 1);
        REQUIRE(world->hunter() == hunter);
        REQUIRE(hunters(*world) == 1);
        REQUIRE_FALSE(world->hunts().call());
    }
    CHECK(hunter->generation() == generation);
}

TEST_CASE("the player's death takes the announced hunter with it, and none is called after it (#479)") {
    auto world = seeded();
    world->set_after_death(AfterDeath::wait);
    world->settings().first_hunter_seconds = 20;
    world->end_round(DeathCause::arrow, {1, 0});
    for (int second = 0; second < 60; ++second)
        stream(*world, 1);
    CHECK_FALSE(world->hunts().call());
    CHECK(hunters(*world) == 0);
    world->continue_round();
    world->settings().first_hunter_seconds = 12;
    stream(*world, 1);
    REQUIRE(world->hunts().call());
    world->reset();
    CHECK_FALSE(world->hunts().call());
}

TEST_CASE("a hunter takes six times the hits of an enemy, on every difficulty, and its size is 27 (#479)") {
    for (std::size_t i = 0; i < difficulty_count; ++i) {
        CAPTURE(difficulty_presets[i].name);
        auto world = seeded(7, static_cast<Difficulty>(i));
        auto &hunter = hunted(*world, world->get_player().body.position + Vec2{300, 0});
        testing::open_map(world->grid());
        const int hits = 6 * difficulty_presets[i].enemy_hits;
        CHECK(hunter.full_hits() == hits);
        CHECK(hunter.hits_remaining == hits);
        CHECK(hunter.body.radius == 27);
        CHECK_FALSE(hunter.elite());
        for (int left = hits - 1; left >= 0; --left) {
            REQUIRE(world->hunter());
            hit(*world, hunter);
            CHECK(hunter.hits_remaining == left);
        }
        CHECK_FALSE(world->hunter());
        CHECK(world->round_kills() == 1);
        REQUIRE(world->gifts().size() >= 1);
        const auto &gift = world->gifts().back();
        CHECK(gift.large);
        CHECK(gift.position == hunter.body.position);
        CHECK(gift.lasts == 15 * 60);
    }
}

TEST_CASE("the slot of a fallen hunter holds an ordinary enemy again (#479)") {
    auto world = seeded();
    auto &hunter = hunted(*world, world->get_player().body.position + Vec2{300, 0});
    testing::open_map(world->grid());
    fell(*world);
    hunter.set_elite(false);
    hunter.reset();
    CHECK(hunter.is<Wander>());
    CHECK(hunter.body.radius == 20);
    CHECK(hunter.full_hits() == difficulty_presets[2].enemy_hits);
    CHECK_FALSE(world->hunter());
}

TEST_CASE("a hunter comes from a free place just outside the screen that has a way to the player (#479)") {
    for (const Vec2 half : {desktop, phone})
        for (std::uint32_t seed = 1; seed <= 12; ++seed) {
            CAPTURE(half.x);
            CAPTURE(seed);
            auto world = seeded(seed);
            world->settings().first_hunter_seconds = 12;
            stream(*world, 0.1f, half);
            REQUIRE(world->hunts().call());
            const auto from = world->place_of(world->hunts().call()->from);
            const auto away = from - world->get_player().body.position;
            CHECK((std::abs(away.x) > half.x + 27 || std::abs(away.y) > half.y + 27));
            CHECK(std::abs(away.x) < half.x * 9);
            CHECK(std::abs(away.y) < half.y * 9);
            const auto cell = Grid::cell_of(from);
            CHECK(world->grid().cell(cell.row, cell.column) == 0);
            const auto &floor = world->grid().navigation();
            CHECK_FALSE(floor.path(from, world->get_player().body.position).empty());
            while (!world->hunter())
                stream(*world, 0.5f, half);
            CHECK(world->hunter()->body.position == from);
        }
}

TEST_CASE("the way a hunter comes from differs from seed to seed (#479)") {
    std::vector<std::pair<int, int>> places;
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        auto world = seeded(seed);
        world->settings().first_hunter_seconds = 0;
        stream(*world, 0.1f);
        REQUIRE(world->hunts().call());
        const auto away = world->place_of(world->hunts().call()->from) - world->get_player().body.position;
        places.emplace_back(away.x > 0, away.y > 0);
    }
    for (const auto &quarter : {std::pair{0, 0}, std::pair{0, 1}, std::pair{1, 0}, std::pair{1, 1}})
        CHECK(std::ranges::count(places, quarter) > 0);
}

TEST_CASE(
    "the announced place stays ahead of a player who walks to it, and never comes on the screen (#479)") {
    auto world = seeded();
    world->settings().first_hunter_seconds = 12;
    stream(*world, 0.1f);
    REQUIRE(world->hunts().call());
    const auto first = world->hunts().call()->from;
    const auto route = world->grid().navigation().path(world->get_player().body.position,
                                                       world->place_of(world->hunts().call()->from));
    REQUIRE_FALSE(route.empty());
    bool moved = false;
    for (const auto point : route) {
        world->get_player().body.position = point;
        stream(*world, 0.001f);
        REQUIRE(world->hunts().call());
        const auto away = world->place_of(world->hunts().call()->from) - point;
        CHECK((std::abs(away.x) > desktop.x + 27 || std::abs(away.y) > desktop.y + 27));
        moved = moved || world->hunts().call()->from != first;
    }
    CHECK(moved);
    CHECK(calls(*world) == 1);
}

TEST_CASE(
    "the maze, the spawns and the gifts of a seed are the same with and without a hunter coming (#479)") {
    const auto played = [](float first) {
        Application application(2001, Balance(Difficulty::hard));
        auto &world = application.simulation();
        world.settings().first_hunter_seconds = first;
        std::vector<std::tuple<Vec2, std::uint64_t, std::size_t, int>> seen;
        FrameInput frame{.commands = {}, .viewport = {1280, 720}, .steps = 2, .invulnerable = true};
        frame.commands.shoot = true;
        for (int step = 0; step < 900 && !world.hunter(); ++step) {
            frame.commands.direction = kinetra::unit_vector(float(step) / 60);
            frame.commands.aim = to_world(world.get_player().body.position + Vec2{100, 40});
            application.run_frame(frame);
            for (const auto &enemy : world.get_enemies())
                if (enemy.is_active && !world.hunter())
                    seen.emplace_back(enemy.body.position, enemy.generation(), world.gifts().size(),
                                      enemy.hits_remaining);
        }
        CHECK(bool(world.hunter()) == (first < never));
        return seen;
    };
    const auto with = played(25), without = played(never);
    REQUIRE(with.size() > 1000);
    REQUIRE(without.size() > with.size());
    CHECK(std::equal(with.begin(), with.end(), without.begin()));
}

TEST_CASE("a hunter's touch costs 20 health, once a second, stays, and ends the round (#479)") {
    auto world = seeded();
    world->set_after_death(AfterDeath::wait);
    auto &player = world->get_player();
    auto &hunter = hunted(*world, player.body.position + Vec2{46, 0});
    testing::open_map(world->grid());
    player.health = 60;
    player.mana = 50;
    hunter.weapon().start_cooldown(1000);
    std::vector<float> health;
    for (int decision = 0; decision < 41; ++decision) {
        hunter.tick();
        health.push_back(player.health);
    }
    CHECK(health[0] == 40);
    CHECK(health[19] == 40);
    CHECK(health[20] == 20);
    CHECK(health[39] == 20);
    CHECK(health[40] <= 0);
    CHECK(player.mana == 50);
    CHECK(world->hunter() == &hunter);
    REQUIRE(world->round_over());
    CHECK(world->round_over()->cause == DeathCause::hunter);
    CHECK(world->round_over()->from.x > 0.99f);
    CHECK(std::ranges::count(world->moments(), MomentKind::player_hit, &Moment::kind) == 2);
    const auto over = player.health;
    for (int decision = 0; decision < 60; ++decision)
        hunter.tick();
    CHECK(player.health == over);
}

TEST_CASE("a hunter touches only when the edges meet, and not a player who cannot be hurt (#479)") {
    for (const float off : {-1.f, 1.f})
        for (const bool invulnerable : {false, true}) {
            CAPTURE(off);
            CAPTURE(invulnerable);
            auto world = seeded();
            auto &player = world->get_player();
            auto &hunter = hunted(*world, player.body.position + Vec2{47 + off, 0});
            testing::open_map(world->grid());
            hunter.invulnerable = invulnerable;
            hunter.weapon().start_cooldown(1000);
            hunter.tick();
            CHECK(player.health == (off < 0 && !invulnerable ? 80 : 100));
        }
}

TEST_CASE("a round that starts again at the hunter's last touch leaves no hunter behind (#479)") {
    auto world = seeded();
    REQUIRE(world->after_death() == AfterDeath::restart);
    auto &player = world->get_player();
    auto &hunter = hunted(*world, player.body.position + Vec2{40, 0});
    player.health = 20;
    testing::decision_tick(*world);
    CHECK(world->reset_count() == 1);
    CHECK(world->last_round()->cause == DeathCause::hunter);
    CHECK_FALSE(hunter.is_active);
    CHECK(hunters(*world) == 0);
    CHECK(player.health == player.max_health);
}

TEST_CASE("a hunter never turns kamikaze and never flees, also with its last hit and no arrows (#479)") {
    auto world = arena();
    testing::carve(world->grid(), 20, 20, 24, 40);
    auto &hunter = *world->hunter();
    world->get_player().body.position = cell_center(22, 22);
    hunter.body.position = cell_center(22, 38);
    hunter.hits_remaining = 1;
    for (int i = 0; i < 9; ++i)
        hunter.weapon().fire();
    REQUIRE(hunter.weapon().empty());
    float distance = 1e9f;
    for (int second = 0; second < 14; ++second) {
        world->get_player().health = world->get_player().max_health;
        live(*world, 60);
        REQUIRE(world->hunter() == &hunter);
        CHECK(hunter.is<Hunt>());
        const float now = kinetra::length(hunter.body.position - world->get_player().body.position);
        CHECK((now < distance - 60 || now < 60));
        distance = now;
    }
    CHECK(distance < 60);
}

TEST_CASE("a hunter shoots while it comes, and loads two arrows when it has none left (#479)") {
    auto world = arena();
    testing::carve(world->grid(), 20, 20, 24, 40);
    auto &hunter = *world->hunter();
    world->get_player().body.position = cell_center(22, 22);
    int shots = 0, most = 0;
    for (int second = 0; second < 90; ++second) {
        hunter.body.position = cell_center(22, 38);
        const int before = hunter.weapon().arrows_fired();
        for (int decision = 0; decision < 20; ++decision) {
            hunter.tick();
            most = std::max(most, hunter.weapon().arrows_fired());
        }
        shots += hunter.weapon().arrows_fired() > before;
    }
    int arrows = 0;
    for (const auto &arrow : world->get_arrows())
        arrows += arrow.is_active;
    CHECK(arrows > 20);
    CHECK(most == Weapon::capacity);
    CHECK(shots > 20);
}

TEST_CASE("a hunter passes an enemy and an elite that block its corridor, and pushes neither (#479)") {
    for (const bool elite : {false, true}) {
        CAPTURE(elite);
        auto world = arena();
        testing::carve(world->grid(), 20, 20, 20, 32);
        world->get_player().body.position = cell_center(20, 21);
        auto &hunter = *world->hunter();
        hunter.body.position = cell_center(20, 31);
        std::vector<std::pair<Enemy *, Vec2>> blocking;
        std::size_t slot = 100;
        for (const float at : {25.f, 27.f}) {
            auto &enemy = testing::wake(*world, slot++, cell_center(20, 0) + Vec2{at * 100, 0});
            enemy.set_elite(elite);
            enemy.reset();
            enemy.target = enemy.body.position;
            blocking.emplace_back(&enemy, enemy.body.position);
        }
        int ticks = 0;
        for (; ticks < 1200 && hunter.body.position.x > cell_center(20, 24).x; ++ticks) {
            if (ticks % 3 == 0) {
                hunter.target = world->get_player().body.position;
                world->plan_pursuits();
                hunter.tick();
            }
            world->update_enemies(1, true);
            for (const auto &[enemy, at] : blocking) {
                CHECK(kinetra::length(enemy->body.position - at) < 6);
                enemy->body.position = at;
                enemy->body.velocity = {};
            }
        }
        CHECK(ticks < 360);
    }
}

TEST_CASE("a hunter whose route is used up around a corner takes a new one and walks on (#479)") {
    auto world = arena();
    testing::carve(world->grid(), 20, 20, 20, 26);
    testing::carve(world->grid(), 20, 20, 26, 20);
    auto &hunter = *world->hunter();
    world->get_player().body.position = cell_center(26, 20);
    hunter.body.position = cell_center(20, 26);
    hunter.route.follow({hunter.body.position + Vec2{-20, 0}});
    const auto from = hunter.body.position;
    live(*world, 60);
    CHECK(kinetra::length(hunter.body.position - from) > 80);
    for (int tick = 0; tick < 400 && !hunter.line_of_sight; tick += 3)
        live(*world, 3, tick);
    CHECK(hunter.line_of_sight);
}

TEST_CASE("neither side of a meeting with a hunter is pushed (#479)") {
    for (const bool hunter_moves : {false, true}) {
        CAPTURE(hunter_moves);
        auto world = arena();
        testing::open_map(world->grid());
        world->get_player().body.position = cell_center(20, 60);
        auto &hunter = *world->hunter();
        hunter.body.position = cell_center(20, 20);
        auto &other = testing::wake(*world, 100, hunter.body.position + Vec2{10, 4});
        other.set_elite(true);
        world->neighbors().index(world->get_enemies());
        auto &mover = hunter_moves ? hunter : other;
        auto &still = hunter_moves ? other : hunter;
        const auto before = still.body.position;
        mover.target = world->get_player().body.position;
        mover.update(1);
        CHECK(still.body.position == before);
        CHECK(mover.separation() == Vec2{});
        CHECK(mover.contacts().empty());
    }
}

TEST_CASE("a crate wedged in its corridor does not stop a hunter (#479)") {
    auto world = arena();
    auto &grid = world->grid();
    REQUIRE_FALSE(world->crates().all().empty());
    const auto crate = world->crates().all().front().body.position;
    const auto cell = Grid::cell_of(crate);
    testing::carve(grid, cell.row, cell.column - 1, cell.row, cell.column + 8);
    testing::carve(grid, cell.row, cell.column - 1, cell.row + 4, cell.column - 1);
    world->get_player().body.position = cell_center(cell.row + 4, cell.column - 1);
    auto &hunter = *world->hunter();
    hunter.body.position = cell_center(cell.row, cell.column + 8);
    int ticks = 0;
    while (ticks < 1800 && kinetra::length(hunter.body.position - world->get_player().body.position) > 60) {
        live(*world, 3, ticks);
        ticks += 3;
        const auto at = Grid::cell_of(world->crates().all().front().body.position);
        CHECK(grid.cell(at.row, at.column) == 0);
    }
    CHECK(ticks < 900);
}

TEST_CASE("a hunter walks past an ally: its touch does nothing, its arrow costs one, and the ally shoots it "
          "(#479)") {
    auto world = arena();
    testing::carve(world->grid(), 20, 20, 20, 40);
    world->get_player().body.position = cell_center(20, 21);
    auto &hunter = *world->hunter();
    hunter.body.position = cell_center(20, 30);
    hunter.weapon().start_cooldown(1000);
    auto &ally = world->ally();
    ally.free(cell_center(20, 25));
    CHECK(ally.nearest_enemy() == &hunter);
    hunter.body.position = ally.body.position + Vec2{3, 0};
    for (int decision = 0; decision < 40; ++decision)
        hunter.tick();
    CHECK(ally.hits_left() == Ally::full_hits);
    CHECK(ally.standing());
    hunter.body.position = cell_center(20, 28);
    hunter.weapon().start_cooldown(0);
    hunter.target = world->get_player().body.position;
    hunter.tick();
    for (int tick = 0; tick < 60 && ally.hits_left() == Ally::full_hits; ++tick)
        world->update_arrows(1, false);
    CHECK(ally.hits_left() == Ally::full_hits - 1);
    const int hits = hunter.hits_remaining;
    for (int tick = 0; tick < 60 && hunter.hits_remaining == hits; ++tick) {
        ally.tick();
        world->update_bolts(1);
    }
    CHECK(hunter.hits_remaining == hits - 1);
}

TEST_CASE("a hunter in a branch goes on with the plan it had, instead of searching anew (#479)") {
    auto world = arena();
    auto &grid = world->grid();
    testing::carve(grid, 20, 20, 26, 26);
    for (int row = 21; row <= 25; ++row)
        for (int column = 21; column <= 25; ++column)
            grid.set_cell(row, column, 1);
    auto &player = world->get_player();
    auto &hunter = *world->hunter();
    hunter.body.position = cell_center(26, 26);
    player.body.position = cell_center(20, 20);
    world->plan_pursuits();
    REQUIRE(world->hunter_search());
    REQUIRE(hunter.pursuit_goal);
    const auto nodes = world->hunter_search()->nodes;
    const auto start = Grid::cell_of(hunter.body.position), goal = Grid::cell_of(*hunter.pursuit_goal);
    hunter.body.position =
        cell_center(start.row + (goal.row > start.row) - (goal.row < start.row),
                    start.column + (goal.column > start.column) - (goal.column < start.column));
    const auto branch = world->copy();
    REQUIRE(branch->hunter());
    for (auto *each : {world.get(), branch.get()}) {
        each->plan_pursuits();
        REQUIRE(each->hunter_search());
        CHECK(each->hunter_search()->nodes == nodes);
    }
    CHECK(branch->hunter()->pursuit_goal == hunter.pursuit_goal);
}

TEST_CASE("a hunter searches at level 2 also when the horde does not, and only for itself (#479)") {
    CHECK(hunter_strength == 2);
    for (const int strength : {0, 1, 2, 4}) {
        CAPTURE(strength);
        auto world = arena();
        auto &grid = world->grid();
        testing::carve(grid, 20, 20, 26, 26);
        testing::carve(grid, 20, 20, 20, 26);
        for (int row = 21; row <= 25; ++row)
            for (int column = 21; column <= 25; ++column)
                grid.set_cell(row, column, 1);
        world->enemy_tuning().strength = strength;
        world->get_player().body.position = cell_center(20, 20);
        auto &hunter = *world->hunter();
        hunter.body.position = cell_center(26, 26);
        auto &other = testing::wake(*world, 100, cell_center(26, 25));
        other.reset();
        testing::enter(other, testing::AiState::pursue);
        world->plan_pursuits();
        REQUIRE(world->hunter_search());
        CHECK(world->hunter_search()->slots == std::vector<std::size_t>{*world->hunts().slot()});
        CHECK(hunter.pursuit_goal.has_value());
        CHECK_FALSE(world->hunter_search()->monte_carlo);
        CHECK(world->hunter_search()->nodes > 0);
        CHECK(world->pursuit_group().has_value() == (strength > 0));
        CHECK(other.pursuit_goal.has_value() == (strength > 0));
        if (strength > 0)
            CHECK(world->pursuit_group()->slots == std::vector<std::size_t>{100});
        hunter.line_of_sight = true;
        world->plan_pursuits();
        CHECK_FALSE(world->hunter_search());
        CHECK_FALSE(hunter.pursuit_goal);
    }
}

namespace {
int ticks_to_sight(bool searches, int size, int start, float force = EnemyTuning{}.hunt_force) {
    auto world = arena();
    world->enemy_tuning().hunt_force = force;
    auto &grid = world->grid();
    const int first = 40, last = first + size + 1;
    testing::carve(grid, first, first, last, last);
    for (int row = first + 1; row < last; ++row)
        for (int column = first + 1; column < last; ++column)
            grid.set_cell(row, column, 1);
    const std::array corners{cell_center(first, first), cell_center(first, last), cell_center(last, last),
                             cell_center(last, first)};
    auto &player = world->get_player();
    player.body.position = corners[0] + (corners[1] - corners[0]) * 0.5f;
    auto &hunter = *world->hunter();
    hunter.body.position = corners[2] + (corners[3] - corners[2]) * (float(start) / 4);
    hunter.weapon().start_cooldown(1e6f);
    std::size_t next = 1;
    const float speed = player.settling_speed(1);
    for (int tick = 0; tick < a_minute; ++tick) {
        const auto way = corners[next] - player.body.position;
        if (kinetra::length(way) <= speed) {
            player.body.position = corners[next];
            next = (next + 1) % corners.size();
        } else {
            player.body.velocity = kinetra::normalized(way) * speed;
            player.body.position += player.body.velocity;
        }
        if (tick % 3 == 0) {
            hunter.target = player.body.position;
            if (searches)
                world->plan_pursuits();
            hunter.tick();
        }
        world->update_enemies(1, true);
        if (hunter.line_of_sight)
            return tick;
    }
    return a_minute;
}
}

TEST_CASE("a hunter meets a player who runs around a block within seven seconds, wherever it starts (#479)") {
    for (const int size : {3, 4, 5})
        for (const int start : {0, 1, 2, 3, 4}) {
            CAPTURE(size);
            CAPTURE(start);
            CHECK(ticks_to_sight(true, size, start) < 7 * 60);
        }
}

TEST_CASE(
    "at a pursuer's speed the search catches a player that a follower runs behind for a minute (#479)") {
    const float speed = EnemyTuning{}.pursue_force;
    int caught = 0, followed = 0;
    for (const int size : {3, 4, 5})
        for (const int start : {0, 1, 2, 3, 4}) {
            caught += ticks_to_sight(true, size, start, speed) < a_minute;
            followed += ticks_to_sight(false, size, start, speed) < a_minute;
        }
    CHECK(caught >= 14);
    CHECK(followed <= 12);
    CHECK(ticks_to_sight(true, 5, 3, speed) < 7 * 60);
    CHECK(ticks_to_sight(false, 5, 3, speed) == a_minute);
}

TEST_CASE("the window that follows a running player never drops the hunter (#479)" *
          doctest::test_suite("long")) {
    for (const Vec2 viewport : {Vec2{1280, 720}, Vec2{390, 844}}) {
        CAPTURE(viewport.x);
        Application application(2001, Balance(Difficulty::hard));
        auto &world = application.simulation();
        world.settings().first_hunter_seconds = 12;
        FrameInput frame{.commands = {}, .viewport = viewport, .steps = 1, .invulnerable = true};
        while (!world.hunter())
            application.run_frame(frame);
        const auto *hunter = world.hunter();
        const auto generation = hunter->generation();
        std::mt19937 random(5);
        std::vector<Vec2> way;
        auto corner = world.window_corner();
        int shifts = 0;
        for (int tick = 0; tick < 12000; ++tick) {
            const auto at = world.get_player().body.position;
            if (way.empty()) {
                const auto cell = Grid::cell_of(at);
                const auto goal = world.grid().generate_grid_entry({cell.row + 4, cell.column + 4}, random);
                way = plan_route(world.grid(), at, Grid::center_of(goal));
                if (way.empty())
                    way.push_back(at);
            }
            const auto offset = way.front() - at;
            frame.commands.direction =
                kinetra::length(offset) > 0 ? kinetra::flip_y(kinetra::normalized(offset)) : Vec2{};
            if (kinetra::length(offset) < 30)
                way.erase(way.begin());
            application.run_frame(frame);
            if (const auto now = world.window_corner(); now != corner) {
                ++shifts;
                corner = now;
                way.clear();
            }
            REQUIRE(world.hunter() == hunter);
            REQUIRE(hunter->generation() == generation);
            REQUIRE_FALSE(hunter->frozen);
            const auto away = hunter->body.position - world.get_player().body.position;
            REQUIRE(std::abs(away.x) < viewport.x * 5);
            REQUIRE(std::abs(away.y) < viewport.y * 5);
        }
        CHECK(shifts >= 2);
    }
}

TEST_CASE("a full table of enemies takes no hunter away to make room, and one still comes (#479)") {
    auto world = seeded();
    testing::open_map(world->grid());
    const auto player = world->get_player().body.position;
    const auto park = [&](float away) {
        for (std::size_t slot = 0; slot < world->get_enemies().get_capacity(); ++slot)
            if (auto &enemy = world->get_enemies()[slot]; !enemy.hunter()) {
                testing::wake(*world, slot, player + Vec2{away, float(slot)});
                enemy.frozen = true;
            }
    };
    park(5900);
    auto &hunter = testing::send_hunter(*world, player + Vec2{7000, 0});
    const auto generation = hunter.generation();
    for (int spawn = 0; spawn < 40; ++spawn) {
        park(5900);
        hunter.body.position = player + Vec2{7000, 0};
        hunter.frozen = true;
        stream(*world, 2);
        REQUIRE(world->hunter() == &hunter);
        REQUIRE(hunter.generation() == generation);
        REQUIRE_FALSE(hunter.frozen);
    }
}

TEST_CASE("a hunter that the shifted window no longer holds comes in again near the player (#479)") {
    auto world = seeded();
    auto &player = world->get_player();
    auto &hunter = hunted(*world, player.body.position + Vec2{400, 0});
    const auto generation = hunter.generation();
    hunter.hits_remaining = 5;
    player.body.position = cell_center(77, 107);
    hunter.body.position = cell_center(77, 10);
    REQUIRE(world->stream_around_player().x > 0);
    REQUIRE(world->hunter() == &hunter);
    stream(*world, 0);
    REQUIRE(world->hunter() == &hunter);
    CHECK(hunter.generation() == generation);
    CHECK(hunter.hits_remaining == 5);
    CHECK_FALSE(hunter.frozen);
    const auto away = hunter.body.position - player.body.position;
    CHECK(std::abs(away.x) < desktop.x * 9);
    CHECK(std::abs(away.y) < desktop.y * 9);
    CHECK((std::abs(away.x) > desktop.x || std::abs(away.y) > desktop.y));
}

TEST_CASE("a hunter without a way to the player comes in again at a place that has one (#479)") {
    auto world = seeded();
    const auto player = world->get_player().body.position;
    auto &hunter = hunted(*world, player + Vec2{1000, 0});
    const auto cell = Grid::cell_of(hunter.body.position);
    for (int row = cell.row - 1; row <= cell.row + 1; ++row)
        for (int column = cell.column - 1; column <= cell.column + 1; ++column)
            world->grid().set_cell(row, column, row != cell.row || column != cell.column);
    hunter.tick();
    CHECK(hunter.frozen);
    stream(*world, 0);
    REQUIRE(world->hunter() == &hunter);
    CHECK_FALSE(hunter.frozen);
    CHECK_FALSE(world->grid().navigation().path(hunter.body.position, player).empty());
}

TEST_CASE("a player with a hunter that lives has it near within a minute, in played rounds (#479)" *
          doctest::test_suite("long")) {
    for (const std::uint32_t seed : {1u, 42u, 2001u}) {
        CAPTURE(seed);
        Application application(seed, Balance(Difficulty::medium));
        auto &world = application.simulation();
        world.settings().first_hunter_seconds = 12;
        FrameInput frame{.commands = {}, .viewport = {1280, 720}, .steps = 1, .invulnerable = true};
        while (!world.hunter())
            application.run_frame(frame);
        int ticks = 0;
        while (ticks < 60 * 60 && !world.hunter()->line_of_sight) {
            application.run_frame(frame);
            ++ticks;
        }
        CHECK(ticks < 60 * 60);
    }
}
