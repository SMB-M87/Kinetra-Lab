#include "dotio/entities/crates.h"
#include "dotio/entities/pickups.h"
#include "dotio/moments.h"
#include "dotio/simulation.h"
#include "dotio/testing/worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace dotio;
using dotio::testing::AiState;
using kinetra::Vec2;

namespace {
constexpr Vec2 screen{640, 360};

void stream(Simulation &world, float seconds, Vec2 half = screen) {
    world.stream_enemies(world.get_player().body.position, half, half * 8, half * 12, seconds);
}

Enemy *standing(Simulation &world) {
    for (auto &enemy : world.get_enemies())
        if (enemy.is_active)
            return &enemy;
    return nullptr;
}

Enemy &next_spawn(Simulation &world, float seconds = 1, Vec2 half = screen) {
    for (auto &enemy : world.get_enemies())
        enemy.is_active = false;
    while (!standing(world))
        stream(world, seconds, half);
    return *standing(world);
}

std::unique_ptr<Simulation> spawning_world(std::uint32_t seed, Difficulty difficulty, float first,
                                           float later) {
    auto world = std::make_unique<Simulation>();
    world->initialize(seed, difficulty);
    world->settings().first_elite_share = first;
    world->settings().later_elite_share = later;
    return world;
}

double share_of(Simulation &world, int spawns, float seconds) {
    int elites = 0;
    for (int i = 0; i < spawns; ++i)
        elites += next_spawn(world, seconds).elite();
    return double(elites) / spawns;
}

Enemy &place(Simulation &world, bool elite, Vec2 at, AiState state = AiState::pursue) {
    auto &enemy = testing::wake(world, 0, at);
    enemy.set_elite(elite);
    enemy.reset();
    testing::enter(enemy, state);
    return enemy;
}

void hit(Simulation &world, const Enemy &enemy) {
    world.add_bolt(enemy.body.position - Vec2{60, 0}, {60, 0});
    world.update_bolts(1);
}

void beat(Simulation &world, Vec2 at, bool elite = true) {
    place(world, elite, at).hits_remaining = 1;
    hit(world, world.get_enemies()[0]);
    REQUIRE_FALSE(world.get_enemies()[0].is_active);
}
}

TEST_CASE("the share of elites grows in a straight line for five minutes and then stays (#479)") {
    using Shares = std::pair<float, float>;
    const std::vector<Shares> wanted{{0.01f, 0.04f}, {0.02f, 0.08f}, {0.03f, 0.1f}, {0.04f, 0.12f}};
    for (std::size_t i = 0; i < difficulty_count; ++i) {
        const auto [first, later] = wanted[i];
        CAPTURE(difficulty_presets[i].name);
        CHECK(difficulty_presets[i].first_elite_share == first);
        CHECK(difficulty_presets[i].later_elite_share == later);
        auto world = std::make_unique<Simulation>();
        world->initialize(42, static_cast<Difficulty>(i));
        CHECK(world->elite_share() == first);
        stream(*world, 75);
        CHECK(world->elite_share() == doctest::Approx(first + (later - first) / 4));
        stream(*world, 75);
        CHECK(world->elite_share() == doctest::Approx((first + later) / 2));
        stream(*world, 150);
        CHECK(world->elite_share() == doctest::Approx(later));
        stream(*world, 1000);
        CHECK(world->elite_share() == doctest::Approx(later));
        world->reset();
        CHECK(world->elite_share() == first);
    }
}

TEST_CASE("a new enemy is an elite as often as the share of its moment says (#479)") {
    for (const float share : {0.f, 0.1f, 0.5f, 1.f}) {
        CAPTURE(share);
        auto world = spawning_world(42, Difficulty::hard, share, share);
        CHECK(std::abs(share_of(*world, 1500, 1) - double(share)) < 0.03);
    }
    auto rising = spawning_world(42, Difficulty::hard, 0, 1);
    CHECK(share_of(*rising, 40, 0.001f) < 0.1);
    stream(*rising, 300);
    CHECK(share_of(*rising, 100, 1) == 1);
}

TEST_CASE("an elite takes three times the hits and is 1.4 times as large, on every difficulty (#479)") {
    CHECK(Enemy::elite_radius == doctest::Approx(1.4f * Enemy::radius));
    for (std::size_t i = 0; i < difficulty_count; ++i) {
        CAPTURE(difficulty_presets[i].name);
        for (const bool elite : {false, true}) {
            CAPTURE(elite);
            const float share = elite ? 1 : 0;
            auto world = spawning_world(7, static_cast<Difficulty>(i), share, share);
            auto &enemy = next_spawn(*world);
            testing::open_map(world->grid());
            const int hits = difficulty_presets[i].enemy_hits * (elite ? 3 : 1);
            CHECK(enemy.elite() == elite);
            CHECK(enemy.body.radius == (elite ? 28 : 20));
            CHECK(enemy.full_hits() == hits);
            CHECK(enemy.hits_remaining == hits);
            for (int left = hits - 1; left >= 0; --left) {
                REQUIRE(enemy.is_active);
                hit(*world, enemy);
                CHECK(enemy.hits_remaining == left);
                CHECK(enemy.full_hits() == hits);
            }
            CHECK_FALSE(enemy.is_active);
            CHECK(world->round_kills() == 1);
        }
    }
}

TEST_CASE("an enemy that comes back is drawn again: an elite may return as an ordinary one (#479)") {
    auto world = spawning_world(42, Difficulty::medium, 1, 1);
    auto &elite = next_spawn(*world);
    REQUIRE(elite.elite());
    world->settings().first_elite_share = world->settings().later_elite_share = 0;
    for (auto &enemy : world->get_enemies())
        enemy.is_active = &enemy != &elite;
    for (auto &enemy : world->get_enemies())
        enemy.body.position = world->get_player().body.position + screen * 7;
    elite.is_active = false;
    for (int second = 0; second < 600 && !elite.is_active; ++second) {
        for (auto &enemy : world->get_enemies())
            if (&enemy != &elite && enemy.is_active)
                enemy.body.position = world->get_player().body.position + screen * 7;
        stream(*world, 1);
    }
    REQUIRE(elite.is_active);
    CHECK_FALSE(elite.elite());
    CHECK(elite.body.radius == 20);
    CHECK(elite.full_hits() == 2);
    CHECK(elite.hits_remaining == 2);
}

TEST_CASE("an elite reset where it stands stays an elite with all its hits, by the hits of then (#479)") {
    auto world = testing::fixture();
    auto &enemy = place(*world, true, {850, 550});
    hit(*world, enemy);
    CHECK(enemy.hits_remaining == 2);
    world->settings().enemy_hits = 5;
    CHECK(enemy.full_hits() == 3);
    enemy.reset();
    CHECK(enemy.elite());
    CHECK(enemy.body.radius == 28);
    CHECK(enemy.full_hits() == 15);
    CHECK(enemy.hits_remaining == 15);
}

TEST_CASE("the draw of an elite takes no number that the maze, the spawns or the enemies use (#479)") {
    const auto spawns = [](std::uint32_t seed, float share) {
        auto world = spawning_world(seed, Difficulty::hard, share, share);
        world->get_player().body.position += Vec2{72, 80};
        std::vector<std::tuple<Vec2, float, float, float>> result;
        for (int i = 0; i < 30; ++i) {
            const auto &enemy = next_spawn(*world);
            CHECK(enemy.elite() == (share == 1));
            result.emplace_back(enemy.body.position, enemy.fear, enemy.wander_heading, enemy.wander_side);
        }
        return result;
    };
    for (const std::uint32_t seed : {1u, 42u, 2001u}) {
        CAPTURE(seed);
        CHECK(spawns(seed, 1) == spawns(seed, 0));
    }
}

TEST_CASE("no elite appears inside the screen, on a desktop or on a phone (#479)") {
    for (const Vec2 half : {Vec2{640, 360}, Vec2{195, 422}}) {
        CAPTURE(half.x);
        auto world = spawning_world(42, Difficulty::hard, 1, 1);
        float nearest = 1e6f;
        for (int i = 0; i < 400; ++i) {
            const auto away =
                next_spawn(*world, 0.01f, half).body.position - world->get_player().body.position;
            nearest = std::min(nearest, std::max(std::abs(away.x) - half.x, std::abs(away.y) - half.y));
        }
        CHECK(nearest > Enemy::elite_radius);
        CHECK(nearest < 150);
    }
}

TEST_CASE("an elite and an ordinary enemy touch the player when their edges meet (#479)") {
    for (const auto &[elite, reach] : {std::pair{false, 40.f}, std::pair{true, 48.f}})
        for (const bool kamikaze : {false, true})
            for (const float off : {-1.f, 1.f}) {
                CAPTURE(elite);
                CAPTURE(kamikaze);
                CAPTURE(off);
                auto world = testing::fixture();
                auto &player = world->get_player();
                player.mana = 50;
                auto &enemy = place(*world, elite, player.body.position + Vec2{reach + off, 0},
                                    kamikaze ? AiState::kamikaze : AiState::pursue);
                enemy.tick();
                CHECK(enemy.is_active == (off > 0));
                CHECK(player.health == (kamikaze && off < 0 ? 70 : 100));
                CHECK(player.mana == (!kamikaze && off < 0 ? 70 : 50));
            }
}

TEST_CASE("an elite charges the player only with its last hit, as every enemy does (#479)") {
    for (const int left : {1, 2, 3}) {
        CAPTURE(left);
        auto world = testing::fixture();
        testing::carve(world->grid(), 1, 1, 10, 10);
        for (int row = 0; row < Grid::rows; ++row)
            for (int column = 0; column < Grid::columns; ++column)
                if (row < 4 || row > 6 || column < 4 || column > 9)
                    world->grid().set_cell(row, column, 1);
        auto &enemy = place(*world, true, {850, 550}, AiState::recover);
        for (int i = 0; i < 9; ++i)
            enemy.weapon().fire();
        enemy.target = world->get_player().body.position;
        enemy.line_of_sight = true;
        enemy.hits_remaining = left;
        testing::decide_by_state(enemy);
        CHECK(enemy.is<Kamikaze>() == (left == 1));
    }
}

TEST_CASE("a beaten elite always leaves a large gift for 15 seconds, on top of its bonus (#479)") {
    for (const float chance : {0.f, 1.f}) {
        CAPTURE(chance);
        auto world = testing::fixture();
        world->settings().kill_gift_chance = chance;
        const Vec2 at{1250, 1150};
        const int kills = 3000;
        int health = 0;
        for (int i = 0; i < kills; ++i) {
            world->get_player().health = 50;
            beat(*world, at);
            CHECK(world->get_player().health == 60);
            REQUIRE(world->gifts().size() == std::size_t(i) + 1);
            const auto &gift = world->gifts().back();
            CHECK(gift.large);
            CHECK(gift.position == at);
            CHECK(gift.lasts == 900);
            CHECK(gift.ticks_left == 900);
            CHECK_FALSE(gift.dead_end);
            health += gift.kind == GiftKind::health;
        }
        CHECK(double(health) / kills == doctest::Approx(1.0 / 3).epsilon(0.1));
        CHECK(world->round_kills() == kills);
        beat(*world, at, false);
        CHECK(world->gifts().size() == std::size_t(kills) + (chance > 0));
        CHECK(world->gifts().back().large == (chance == 0));
    }
}

TEST_CASE("an elite that falls to a bolt after the player's death leaves no gift (#479)") {
    auto world = testing::fixture();
    world->set_after_death(AfterDeath::wait);
    world->end_round(DeathCause::arrow, {1, 0});
    beat(*world, {1250, 1150});
    CHECK(world->gifts().empty());
    CHECK(world->round_kills() == 0);
}

TEST_CASE("a large gift gives twice the amount and is taken from 1.4 times as far (#479)") {
    for (const auto kind : gift_kinds)
        for (const bool large : {false, true}) {
            CAPTURE(static_cast<int>(kind));
            CAPTURE(large);
            auto world = testing::fixture();
            auto &player = world->get_player();
            const auto &given = traits_of(kind);
            player.*given.value = 10;
            const Gift gift{.kind = kind, .position = player.body.position, .large = large};
            const float reach = player.body.radius + (large ? 1.4f : 1) * Pickups::radius;
            CHECK(gift.radius() == doctest::Approx(reach - player.body.radius));
            world->add_gift(gift);
            player.body.position = gift.position + Vec2{reach + 0.5f, 0};
            world->take_gifts();
            REQUIRE(world->gifts().size() == 1);
            player.body.position = gift.position + Vec2{reach - 0.5f, 0};
            world->take_gifts();
            CHECK(world->gifts().empty());
            CHECK(player.*given.value == 10 + (large ? 2 : 1) * given.amount);
            REQUIRE(world->moments().size() == 1);
            const auto &moment = world->moments()[0];
            CHECK(moment.portions == (large ? 2 : 1));
            CHECK(taken_text(kind, moment.portions) ==
                  (large ? (kind == GiftKind::mana ? "+60 MANA" : "+50 HEALTH") : taken_text(kind)));
        }
}

TEST_CASE("emergency aid keeps clear of the whole of a large gift (#479)") {
    for (const bool large : {false, true}) {
        CAPTURE(large);
        auto world = testing::walled_world();
        testing::carve(world->grid(), 150, 146, 150, 150);
        world->add_gift({.kind = GiftKind::health,
                         .position = testing::cell_center(150, 146) + Vec2{0, 50},
                         .large = large});
        for (int i = 0; i < 480; ++i) {
            world->get_player().mana = 0;
            world->take_gifts();
        }
        CHECK(std::ranges::any_of(world->gifts(), [](const Gift &gift) { return gift.runs_out(); }) ==
              !large);
    }
}

TEST_CASE("an elite follows its route round the corners of a corridor one cell wide to the player (#479)") {
    auto world = testing::walled_world();
    auto &grid = world->grid();
    testing::carve(grid, 150, 146, 150, 150);
    testing::carve(grid, 146, 146, 150, 146);
    testing::carve(grid, 146, 146, 146, 150);
    for (auto &enemy : world->get_enemies())
        enemy.is_active = false;
    auto &elite = place(*world, true, testing::cell_center(146, 150));
    for (int updates = 0; updates < 1200 && !elite.line_of_sight; updates += 3)
        testing::run(*world, 3);
    CHECK(elite.line_of_sight);
    CHECK(elite.is<Attack>());
    const auto cell = Grid::cell_of(elite.body.position);
    CHECK(cell.column == 146);
    CHECK(cell.row >= 148);
}

TEST_CASE("an elite and an ordinary enemy get past each other in a corridor one cell wide (#479)") {
    auto world = testing::walled_world();
    testing::carve(world->grid(), 150, 140, 150, 150);
    for (auto &enemy : world->get_enemies())
        enemy.is_active = false;
    const Vec2 left = testing::cell_center(150, 141), right = testing::cell_center(150, 148);
    auto &elite = testing::wake(*world, 0, left);
    elite.set_elite(true);
    auto &other = testing::wake(*world, 1, right + Vec2{0, 3});
    for (int i = 0; i < 1200; ++i) {
        elite.apply_force(kinetra::normalized(right - elite.body.position) * 0.5f, 0);
        other.apply_force(kinetra::normalized(left - other.body.position) * 0.5f, 0);
        world->neighbors().index(world->get_enemies());
        for (auto *enemy : {&elite, &other}) {
            enemy->PhysicsObject::update(1);
            if (const auto contact = kinetra::collide(elite.body, other.body))
                kinetra::resolve_contact(elite.body, other.body, *contact);
            world->grid().handle_grid_collision(*enemy);
        }
    }
    CHECK(kinetra::length(elite.body.position - right) < 30);
    CHECK(kinetra::length(other.body.position - left) < 30);
}
