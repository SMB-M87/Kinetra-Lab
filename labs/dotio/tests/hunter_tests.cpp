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
#include <set>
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
        REQUIRE(world.hunter());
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
    const std::array<Seconds, difficulty_count> wanted{{{360, 300}, {360, 300}, {180, 180}, {120, 180}}};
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

TEST_CASE("the player's death takes the announced hunter with it (#479)") {
    auto world = seeded();
    world->settings().first_hunter_seconds = 12;
    stream(*world, 1);
    REQUIRE(world->hunts().call());
    world->end_round(DeathCause::arrow, {1, 0});
    CHECK_FALSE(world->hunts().call());
    CHECK(hunters(*world) == 0);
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
    std::set<std::pair<bool, bool>> quarters;
    for (std::uint32_t seed = 1; seed <= 20 && quarters.size() < 4; ++seed) {
        auto world = seeded(seed);
        world->settings().first_hunter_seconds = 0;
        stream(*world, 0.1f);
        REQUIRE(world->hunts().call());
        const auto away = world->place_of(world->hunts().call()->from) - world->get_player().body.position;
        quarters.emplace(away.x > 0, away.y > 0);
    }
    CHECK(quarters.size() == 4);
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
    int shots = 0, most = 0, reloads = 0;
    for (int second = 0; second < 90; ++second) {
        hunter.body.position = cell_center(22, 38);
        const int before = hunter.weapon().arrows_fired();
        for (int decision = 0; decision < 20; ++decision) {
            const int fired = hunter.weapon().arrows_fired();
            hunter.tick();
            most = std::max(most, hunter.weapon().arrows_fired());
            if (hunter.weapon().arrows_fired() < fired) {
                ++reloads;
                CHECK(fired == Weapon::capacity);
                CHECK(hunter.weapon().arrows_fired() == Weapon::capacity - 2);
            }
        }
        shots += hunter.weapon().arrows_fired() > before;
    }
    int arrows = 0;
    for (const auto &arrow : world->get_arrows())
        arrows += arrow.is_active;
    CHECK(arrows > 20);
    CHECK(most == Weapon::capacity);
    CHECK(shots > 20);
    CHECK(reloads > 5);
}

TEST_CASE("a hunter that sees the player leaves the rest of its route and comes straight at him (#479)") {
    auto world = arena();
    testing::carve(world->grid(), 20, 20, 30, 30);
    auto &hunter = *world->hunter();
    world->get_player().body.position = cell_center(29, 21);
    hunter.body.position = cell_center(29, 29);
    hunter.route.follow({cell_center(21, 29), cell_center(21, 21), cell_center(29, 21)});
    const auto from = hunter.body.position;
    live(*world, 60);
    CHECK(hunter.line_of_sight);
    CHECK(hunter.body.position.x < from.x - 80);
    CHECK(std::abs(hunter.body.position.y - from.y) < 1);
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

TEST_CASE(
    "a hunter reaches the player past a crate in its corridor and pushes the crate into no wall (#479)") {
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
int ticks_to_sight(bool searches, int size, int start, float force) {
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

TEST_CASE("a hunter walks by its search: at a pursuer's pace, faster than its own, it sees a player who runs "
          "round a block more often than one that follows him (#479)") {
    const float speed = EnemyTuning{}.pursue_force;
    REQUIRE(speed > EnemyTuning{}.hunt_force);
    int searching = 0, following = 0;
    for (const int size : {3, 4, 5})
        for (const int start : {0, 1, 2, 3, 4}) {
            searching += ticks_to_sight(true, size, start, speed) < a_minute;
            following += ticks_to_sight(false, size, start, speed) < a_minute;
        }
    CHECK(searching >= 14);
    CHECK(following <= 13);
    CHECK(searching > following);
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

TEST_CASE("a hunter that comes in again starts from standstill on a way from its new place (#479)") {
    auto world = seeded();
    const auto player = world->get_player().body.position;
    auto &hunter = hunted(*world, player);
    stream(*world, 0, phone);
    const auto &floor = world->grid().navigation();
    const kinetra::DistanceField walk(floor, player);
    std::optional<Vec2> outside;
    for (int cell = 0; cell < floor.width() * floor.height() && !outside; ++cell)
        if (const auto place = floor.center(cell);
            walk.reachable(cell) && std::abs(place.x - player.x) > phone.x * 9 + 100)
            outside = place;
    REQUIRE(outside);
    hunter.body.position = *outside;
    hunter.target = player;
    hunter.tick();
    REQUIRE(hunter.route.following());
    hunter.body.velocity = {0, 5};
    stream(*world, 0, phone);
    REQUIRE(world->hunter() == &hunter);
    REQUIRE(hunter.body.position != *outside);
    CHECK(hunter.body.velocity == Vec2{});
    hunter.tick();
    REQUIRE(hunter.route.following());
    CHECK(kinetra::length(hunter.route.route().front() - hunter.body.position) < 2 * Grid::cell_size);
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

namespace {
float hunting_speed(Simulation &world) {
    return world.hunter()->settling_speed(world.enemy_tuning().hunt_force *
                                          world.difficulty_settings().movement_multiplier);
}

struct RoundTheBlock {
    std::unique_ptr<Simulation> world{arena()};
    float side;
    float at;

    explicit RoundTheBlock(int size) : side(float(size + 1) * 100), at(side / 2) {
        world->set_after_death(AfterDeath::wait);
        auto &grid = world->grid();
        testing::carve(grid, 40, 40, 41 + size, 41 + size);
        for (int row = 41; row <= 40 + size; ++row)
            for (int column = 41; column <= 40 + size; ++column)
                grid.set_cell(row, column, 1);
        world->get_player().body.position = place(at);
        world->hunter()->body.position = place(at + 2 * side);
    }

    float around() const { return 4 * side; }
    float wrapped(float way) const { return std::fmod(std::fmod(way, around()) + around(), around()); }

    Vec2 place(float way) const {
        const float left = wrapped(way), along = std::fmod(left, side);
        const std::array<Vec2, 4> corners{{{0, 0}, {side, 0}, {side, side}, {0, side}}};
        const auto edge = std::min<std::size_t>(std::size_t(left / side), 3);
        const auto from = corners[edge], to = corners[(edge + 1) % 4];
        return cell_center(40, 40) + from + (to - from) * (along / side);
    }

    float way_of(Vec2 position) const {
        float best = 0, nearest = 1e9f;
        for (float way = 0; way < around(); way += 5)
            if (const float off = kinetra::length(place(way) - position); off < nearest) {
                nearest = off;
                best = way;
            }
        return best;
    }

    void run_away() {
        auto &player = world->get_player();
        const float ahead = wrapped(way_of(world->hunter()->body.position) - at);
        at = wrapped(at + player.settling_speed(player.speed) * (ahead < around() / 2 ? -1.f : 1.f));
        player.body.velocity = place(at) - player.body.position;
        player.body.position = place(at);
    }

    bool touched_in(int tick) {
        auto &player = world->get_player();
        auto &hunter = *world->hunter();
        player.health = player.max_health;
        if (tick % 3 == 0) {
            hunter.weapon().start_cooldown(1e6f);
            hunter.target = player.body.position;
            world->plan_pursuits();
            hunter.tick();
        }
        world->update_enemies(1, false);
        return player.health < player.max_health;
    }
};
}

TEST_CASE(
    "a player who keeps running around a block outruns a hunter, and is caught once standing still (#479)") {
    for (const int size : {1, 3, 5}) {
        CAPTURE(size);
        RoundTheBlock chase(size);
        int tick = 0;
        for (; tick < a_minute / 3; ++tick) {
            chase.run_away();
            REQUIRE_FALSE(chase.touched_in(tick));
        }
        chase.world->get_player().body.velocity = {};
        const int half_way = int(chase.around() / 2 / hunting_speed(*chase.world));
        const int stopped = tick;
        while (tick < stopped + 2 * half_way && !chase.touched_in(tick))
            ++tick;
        CHECK(tick - stopped < half_way + 60);
    }
}

TEST_CASE("a hunter walks from where it was announced up to a player who stands still, in any maze (#479)") {
    for (std::uint32_t seed = 1; seed <= 16; ++seed) {
        CAPTURE(seed);
        auto world = seeded(seed, Difficulty::medium);
        world->set_after_death(AfterDeath::wait);
        world->settings().first_hunter_seconds = 12;
        next_hunter(*world, 0.5f);
        auto &player = world->get_player();
        auto &hunter = *world->hunter();
        for (auto &enemy : world->get_enemies())
            if (&enemy != &hunter)
                enemy.is_active = false;
        const auto from = hunter.body.position;
        const auto path = world->grid().navigation().path(from, player.body.position);
        REQUIRE_FALSE(path.empty());
        float way = kinetra::length(path.front() - from);
        for (std::size_t i = 1; i < path.size(); ++i)
            way += kinetra::length(path[i] - path[i - 1]);
        const int wanted = int(way / hunting_speed(*world));
        int tick = 0;
        const auto touched = [&] {
            player.health = player.max_health;
            if (tick % 3 == 0) {
                hunter.weapon().start_cooldown(1e6f);
                testing::decision_tick(*world);
            }
            world->update_enemies(1, false);
            return player.health < player.max_health;
        };
        while (tick < 2 * wanted + 240 && !touched())
            ++tick;
        CHECK(tick <= wanted + 60);
    }
}

TEST_CASE("a hunter that rounds corners out of sight points where it goes, never sideways (#247, #479)") {
    constexpr std::uint32_t mazes = 8;
    int walked = 0, corners = 0, astray = 0;
    float farthest = 0;
    for (std::uint32_t seed = 1; seed <= mazes; ++seed) {
        auto world = seeded(seed, Difficulty::medium);
        REQUIRE(world->enemy_tuning().paths == PathSettings{});
        testing::call_hunter(*world, desktop * 3);
        const auto &hunter = hunted(*world, world->place_of(world->hunts().call()->from));
        std::optional<Vec2> before_corner;
        for (int tick = 0; tick < a_minute; ++tick) {
            if (tick % 3 == 0)
                testing::decision_tick(*world);
            if (hunter.line_of_sight)
                break;
            const auto from = hunter.body.position;
            world->update_enemies(1, false);
            const auto way = hunter.body.position - from;
            if (!hunter.route.following() || way == Vec2{})
                continue;
            ++walked;
            const float off = std::abs(kinetra::signed_angle(way, hunter.heading()));
            astray += off > kinetra::quarter_turn / 2;
            farthest = std::max(farthest, off);
            if (!before_corner)
                before_corner = way;
            if (std::abs(kinetra::signed_angle(*before_corner, way)) > kinetra::quarter_turn / 2) {
                ++corners;
                before_corner = way;
            }
        }
    }
    CAPTURE(walked);
    CAPTURE(farthest);
    CHECK(corners > int(mazes));
    CHECK(astray == 0);
}

TEST_CASE("a hunter that has no way to go points at the player, not where it last went (#479)") {
    auto world = arena();
    testing::carve(world->grid(), 20, 20, 20, 30);
    testing::carve(world->grid(), 20, 30, 30, 30);
    auto &player = world->get_player();
    player.body.position = cell_center(30, 30);
    auto &hunter = *world->hunter();
    hunter.body.position = cell_center(20, 21);
    hunter.target = player.body.position;
    testing::run(*world, 60, 2);
    REQUIRE_FALSE(hunter.frozen);
    REQUIRE(hunter.body.velocity.x > 1);
    world->grid().fill(1);
    hunter.route.stop();
    testing::decision_tick(*world);
    testing::enemy_update(*world);
    REQUIRE(hunter.frozen);
    CHECK(hunter.heading() == kinetra::normalized(player.body.position - hunter.body.position));
}

TEST_CASE("a hunter shoots a quarter as often as an ordinary enemy that sees the player (#479)") {
    const auto decisions_between_shots = [](bool hunts) {
        auto world = arena();
        testing::carve(world->grid(), 20, 20, 24, 40);
        auto &hunter = *world->hunter();
        world->get_player().body.position = cell_center(22, 22);
        auto &shooter = hunts ? hunter : testing::wake(*world, 100, cell_center(22, 27));
        hunter.body.position = cell_center(22, hunts ? 27 : 39);
        if (!hunts) {
            shooter.reset();
            testing::enter(shooter, testing::AiState::attack);
        }
        shooter.target = world->get_player().body.position;
        std::vector<int> shots;
        for (int decision = 0; decision < 4000 && shots.size() < 5; ++decision) {
            const int fired = shooter.weapon().arrows_fired();
            shooter.tick();
            if (shooter.weapon().arrows_fired() > fired)
                shots.push_back(decision);
        }
        REQUIRE(shots.size() == 5);
        return double(shots.back() - shots.front()) / 4;
    };
    CHECK(decisions_between_shots(true) == doctest::Approx(4 * decisions_between_shots(false)).epsilon(0.05));
}

TEST_CASE("an announced hunter waits just off the screen, not at the far side of the maze (#479)") {
    for (const Vec2 half : {desktop, phone})
        for (std::uint32_t seed = 1; seed <= 12; ++seed) {
            CAPTURE(half.x);
            CAPTURE(seed);
            auto world = seeded(seed);
            testing::call_hunter(*world, half);
            const auto away =
                world->place_of(world->hunts().call()->from) - world->get_player().body.position;
            CHECK(std::abs(away.x) < 2 * half.x);
            CHECK(std::abs(away.y) < 2 * half.y);
        }
}

TEST_CASE("a hunter that is due when the round ends is not called over the end screen (#479)") {
    auto world = seeded();
    world->set_after_death(AfterDeath::wait);
    world->end_round(DeathCause::arrow, {1, 0});
    world->settings().first_hunter_seconds = 0;
    stream(*world, 1);
    CHECK_FALSE(world->hunts().call());
    CHECK(calls(*world) == 0);
}

TEST_CASE("a hunter that finds a full table takes the place of the farthest enemy, also of an elite (#479)") {
    auto world = seeded();
    testing::open_map(world->grid());
    const auto player = world->get_player().body.position;
    auto &enemies = world->get_enemies();
    const std::size_t farthest = enemies.get_capacity() / 2;
    const auto fill = [&] {
        for (std::size_t slot = 0; slot < enemies.get_capacity(); ++slot) {
            auto &enemy = testing::wake(*world, slot, player + Vec2{slot == farthest ? 900.f : 300.f, 0});
            enemy.set_elite(true);
            enemy.reset();
        }
    };
    fill();
    testing::call_hunter(*world);
    stream(*world, 13);
    REQUIRE(world->hunter());
    CHECK(world->hunter() == &enemies[farthest]);
    CHECK_FALSE(world->hunter()->elite());
    CHECK(world->hunter()->body.radius == 27);
    CHECK(world->hunter()->full_hits() == 6 * difficulty_presets[2].enemy_hits);
    for (std::size_t slot = 0; slot < enemies.get_capacity(); ++slot)
        if (slot != farthest)
            CHECK((enemies[slot].is_active && enemies[slot].elite()));
}

TEST_CASE("a hunter whose plan leads nowhere goes straight for the player, not away (#479)") {
    auto world = arena();
    testing::carve(world->grid(), 20, 20, 20, 26);
    testing::carve(world->grid(), 20, 20, 26, 20);
    testing::carve(world->grid(), 30, 30, 30, 30);
    auto &hunter = *world->hunter();
    world->get_player().body.position = hunter.target = cell_center(26, 20);
    hunter.body.position = cell_center(20, 26);
    hunter.pursuit_goal = cell_center(30, 30);
    hunter.tick();
    CHECK_FALSE(hunter.frozen);
    REQUIRE(hunter.route.following());
    CHECK(Grid::cell_of(*hunter.route.goal()) == Grid::cell_of(world->get_player().body.position));
}

TEST_CASE("a crate in a corridor is pushed along and costs a hunter no time at all (#479)") {
    const auto walk = [](bool crate) {
        auto world = arena();
        REQUIRE_FALSE(world->crates().all().empty());
        const auto cell = Grid::cell_of(world->crates().all().front().body.position);
        const Vec2 stood = world->crates().all().front().body.position;
        testing::carve(world->grid(), cell.row, cell.column - 8, cell.row, cell.column + 4);
        const auto player = cell_center(cell.row, cell.column - 8);
        auto &hunter = *world->hunter();
        hunter.body.position = cell_center(cell.row, cell.column + 4);
        std::vector<Vec2> way;
        for (int tick = 0; tick < 420; ++tick) {
            world->get_player().body.position = player;
            world->get_player().health = world->get_player().max_health;
            if (tick % 3 == 0)
                testing::decision_tick(*world);
            testing::enemy_update(*world);
            if (crate)
                world->update_objects(1);
            way.push_back(hunter.body.position);
        }
        if (crate)
            CHECK(world->crates().all().front().body.position.x < stood.x - 100);
        return way;
    };
    const auto free = walk(false), blocked = walk(true);
    CHECK(free.back().x < free.front().x - 600);
    CHECK(free == blocked);
}

TEST_CASE("a hunter and an enemy that meet head-on in a corridor walk on as if alone (#479)") {
    const auto meet = [](bool hunts, bool pursues) {
        auto world = arena();
        world->set_passing(true);
        testing::carve(world->grid(), 20, 20, 20, 40);
        testing::carve(world->grid(), 60, 60, 60, 60);
        world->get_player().body.position = cell_center(60, 60);
        auto &hunter = *world->hunter();
        hunter.body.position = cell_center(20, hunts ? 38 : 40);
        if (hunts)
            hunter.route.follow({cell_center(20, 21)});
        auto &other = testing::wake(*world, 100, cell_center(20, 21));
        other.reset();
        testing::enter(other, testing::AiState::pursue);
        if (pursues)
            other.route.follow({cell_center(20, 39)});
        else
            other.is_active = false;
        if (!hunts)
            hunter.is_active = false;
        std::pair<std::vector<Vec2>, std::vector<Vec2>> ways;
        for (int tick = 0; tick < 600; ++tick) {
            testing::enemy_update(*world);
            ways.first.push_back(hunter.body.position);
            ways.second.push_back(other.body.position);
        }
        return ways;
    };
    const auto both = meet(true, true);
    CHECK(both.first.back().x < both.second.back().x);
    CHECK(both.first == meet(true, false).first);
    CHECK(both.second == meet(false, true).second);
}

namespace {
std::unique_ptr<Simulation> block_between(int strength) {
    auto world = arena();
    auto &grid = world->grid();
    testing::carve(grid, 20, 20, 26, 26);
    for (int row = 21; row <= 25; ++row)
        for (int column = 21; column <= 25; ++column)
            grid.set_cell(row, column, 1);
    world->enemy_tuning().strength = strength;
    world->get_player().body.position = cell_center(20, 20);
    world->hunter()->body.position = cell_center(26, 26);
    return world;
}
}

TEST_CASE("a hunter searches further when the horde is stronger than level 2, never less far (#479)") {
    const auto nodes = [](int strength) {
        auto world = block_between(strength);
        world->plan_pursuits();
        REQUIRE(world->hunter_search());
        return world->hunter_search()->nodes;
    };
    const auto level_2 = nodes(2);
    CHECK(nodes(0) == level_2);
    CHECK(nodes(1) == level_2);
    CHECK(nodes(3) > level_2);
    CHECK(nodes(4) > nodes(3));
}

TEST_CASE("a hunter that searches anew or sees the player leaves the horde's plan alone (#479)") {
    auto world = block_between(2);
    auto &hunter = *world->hunter();
    auto &other = testing::wake(*world, 100, cell_center(26, 23));
    other.reset();
    testing::enter(other, testing::AiState::pursue);
    world->plan_pursuits();
    REQUIRE(hunter.pursuit_goal);
    REQUIRE(other.pursuit_goal);
    hunter.body.position = cell_center(23, 26);
    world->plan_pursuits();
    CHECK(hunter.pursuit_goal);
    CHECK(other.pursuit_goal);
    hunter.line_of_sight = true;
    world->plan_pursuits();
    CHECK_FALSE(hunter.pursuit_goal);
    CHECK(other.pursuit_goal);
    hunter.line_of_sight = false;
    testing::enter(other, testing::AiState::wander);
    world->plan_pursuits();
    CHECK(hunter.pursuit_goal);
    CHECK_FALSE(other.pursuit_goal);
}

TEST_CASE("a hunter that searches beside the horde is no part of the horde's expected pursuit (#248, #479)") {
    const auto expected = [](int strength, bool hunts) {
        auto world = block_between(strength);
        auto &hunter = *world->hunter();
        hunter.line_of_sight = !hunts;
        for (const std::size_t slot : {100u, 101u}) {
            auto &other = testing::wake(*world, slot, cell_center(26, 20 + int(slot - 100)));
            other.reset();
            testing::enter(other, testing::AiState::pursue);
        }
        world->plan_pursuits();
        CHECK(world->hunter_search().has_value() == hunts);
        return world->expected_pursuit();
    };
    for (const int strength : {0, 1, 2, 4}) {
        CAPTURE(strength);
        const auto beside = expected(strength, true);
        CHECK(beside.has_value() == (strength > 0));
        CHECK(beside == expected(strength, false));
        if (!beside)
            continue;
        CHECK(beside->pursuers.size() == std::size_t(std::min(strength, 2)));
        for (const auto &track : beside->pursuers)
            CHECK((track.slot == 100 || track.slot == 101));
    }
}

TEST_CASE("a level set for the horde's search leaves the hunter's as it is (#248, #479)") {
    const auto searched = [](std::optional<StrengthLevel> level) {
        auto world = block_between(2);
        auto &other = testing::wake(*world, 100, cell_center(26, 23));
        other.reset();
        testing::enter(other, testing::AiState::pursue);
        world->override_strength_level(level);
        world->plan_pursuits();
        REQUIRE(world->hunter_search());
        CHECK(world->pursuit_group().has_value() == (!level || level->group_size > 0));
        const auto &found = *world->hunter_search();
        return std::tuple{found.goals, found.depth, found.nodes};
    };
    auto shallow = strength_levels[2];
    shallow.budget = 20;
    shallow.set_weights({.territory = 0, .exits = 0, .distance = 1});
    const auto usual = searched(std::nullopt);
    CHECK(std::get<2>(usual) > shallow.budget);
    CHECK(searched(strength_levels[0]) == usual);
    CHECK(searched(shallow) == usual);
}

TEST_CASE("the hunter's search counts on the hunter's own pace, not on a pursuer's (#479)") {
    const auto goals = [](float hunt, float pursue) {
        std::vector<std::pair<int, int>> chosen;
        auto world = block_between(0);
        world->enemy_tuning().hunt_force = hunt;
        world->enemy_tuning().pursue_force = pursue;
        for (int way = 0; way < 24; ++way) {
            const int along = way % 6;
            const std::array cells{cell_center(20, 20 + along), cell_center(20 + along, 26),
                                   cell_center(26, 26 - along), cell_center(26 - along, 20)};
            world->get_player().body.position = cells[std::size_t(way / 6)];
            world->plan_pursuits();
            const auto &goal = world->hunter()->pursuit_goal;
            const auto cell = goal ? Grid::cell_of(*goal) : math::GridEntry{-1, -1};
            chosen.emplace_back(cell.row, cell.column);
        }
        return chosen;
    };
    const auto usual = goals(0.25f, 0.85f);
    CHECK(usual == goals(0.25f, 0.4f));
    CHECK(usual != goals(1, 0.85f));
}

TEST_CASE("a hunter drops the plan it made before the maze's window shifted (#479)") {
    auto world = arena();
    auto &grid = world->grid();
    testing::carve(grid, 70, 107, 76, 113);
    for (int row = 71; row <= 75; ++row)
        for (int column = 108; column <= 112; ++column)
            grid.set_cell(row, column, 1);
    auto &hunter = *world->hunter();
    world->get_player().body.position = cell_center(70, 107);
    hunter.body.position = cell_center(76, 113);
    world->plan_pursuits();
    REQUIRE(hunter.pursuit_goal);
    REQUIRE(world->hunter_search());
    REQUIRE(world->stream_around_player().x > 0);
    REQUIRE(world->hunter() == &hunter);
    CHECK_FALSE(hunter.pursuit_goal);
    CHECK_FALSE(world->hunter_search());
}

TEST_CASE("a hunter that does not see the player keeps its arrows (#479)") {
    auto world = block_between(0);
    auto &hunter = *world->hunter();
    hunter.weapon().start_cooldown(0);
    for (int decision = 0; decision < 200; ++decision) {
        hunter.tick();
        REQUIRE_FALSE(hunter.line_of_sight);
        for (const auto &arrow : world->get_arrows())
            REQUIRE_FALSE(arrow.is_active);
    }
}

TEST_CASE("a new run in the same world starts without the hunter, its call and its plan (#479)") {
    for (const bool lives : {false, true}) {
        CAPTURE(lives);
        auto world = lives ? block_between(0) : seeded();
        if (lives) {
            world->plan_pursuits();
            REQUIRE(world->hunter_search());
        } else {
            testing::call_hunter(*world);
        }
        world->initialize(43, Difficulty::hard);
        CHECK_FALSE(world->hunts().call());
        CHECK_FALSE(world->hunts().slot());
        CHECK(hunters(*world) == 0);
        CHECK_FALSE(world->hunter_search());
        CHECK(next_hunter(*world, 0.25f).came == doctest::Approx(180));
    }
}

TEST_CASE("a restart leaves no plan of the last round's hunter behind (#479)") {
    auto world = block_between(0);
    world->plan_pursuits();
    REQUIRE(world->hunter_search());
    world->reset();
    CHECK_FALSE(world->hunter_search());
}

TEST_CASE("two enemies pass each other the same way with a hunter between them as without (#479)") {
    const auto pass = [](bool hunts) {
        auto world = arena();
        world->set_passing(true);
        testing::carve(world->grid(), 20, 20, 22, 40);
        testing::carve(world->grid(), 60, 60, 60, 60);
        world->get_player().body.position = cell_center(60, 60);
        auto &hunter = *world->hunter();
        hunter.body.position = cell_center(21, 30);
        hunter.is_active = hunts;
        const std::array ends{cell_center(21, 21), cell_center(21, 39)};
        std::array<Enemy *, 2> enemies{};
        for (std::size_t i = 0; i < 2; ++i) {
            enemies[i] = &testing::wake(*world, 100 + i, ends[i]);
            enemies[i]->reset();
            testing::enter(*enemies[i], testing::AiState::pursue);
            enemies[i]->route.follow({ends[1 - i]});
        }
        std::vector<Vec2> way;
        bool passed = false;
        for (int tick = 0; tick < 900; ++tick) {
            testing::enemy_update(*world);
            for (const auto *enemy : enemies) {
                passed = passed || enemy->passing_target;
                way.push_back(enemy->body.position);
            }
        }
        CHECK(passed);
        CHECK(enemies[0]->body.position.x > enemies[1]->body.position.x);
        return way;
    };
    CHECK(pass(true) == pass(false));
}
