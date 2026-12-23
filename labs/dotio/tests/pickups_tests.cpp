#include "dotio/entities/pickups.h"
#include "dotio/frame/tick.h"
#include "dotio/moments.h"
#include "dotio/simulation.h"
#include "dotio/testing/worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace dotio;
using kinetra::Vec2;

namespace {
using Placed = std::tuple<int, int, GiftKind>;

std::unique_ptr<Simulation> world_of(std::uint32_t seed) {
    auto world = std::make_unique<Simulation>();
    world->initialize(seed);
    return world;
}

std::set<Placed> placed(const Simulation &world) {
    std::set<Placed> result;
    for (const auto &gift : world.gifts()) {
        const auto cell = Grid::cell_of(gift.position);
        const auto corner = world.window_corner();
        REQUIRE(gift.dead_end.has_value());
        CHECK(*gift.dead_end == math::GridEntry{cell.row + corner.row, cell.column + corner.column});
        result.insert({gift.dead_end->row, gift.dead_end->column, gift.kind});
    }
    return result;
}

std::set<Placed> inside(const std::set<Placed> &gifts, math::GridEntry corner) {
    std::set<Placed> result;
    for (const auto &gift : gifts)
        if (std::get<0>(gift) >= corner.row && std::get<0>(gift) < corner.row + Grid::rows &&
            std::get<1>(gift) >= corner.column && std::get<1>(gift) < corner.column + Grid::columns)
            result.insert(gift);
    return result;
}

void go_to(Simulation &world, Vec2 absolute) {
    world.get_player().body.position = absolute - world.world_offset();
    REQUIRE(world.stream_around_player() != Vec2{});
}

void play_tick(Simulation &world, const TickInput &input = {}) {
    GameTick tick;
    Vec2 aim = world.get_player().body.position + Vec2{100, 0};
    TickContext context{world, input, aim};
    tick.run(context);
}
}

TEST_CASE("touching a gift gives mana or health up to the player's most, once (#478)") {
    struct Case {
        GiftKind kind;
        float Player::*value;
        float before, after;
    };
    for (const auto &[kind, value, before, after] :
         {Case{GiftKind::mana, &Player::mana, 20, 50}, Case{GiftKind::mana, &Player::mana, 85, 100},
          Case{GiftKind::health, &Player::health, 20, 45},
          Case{GiftKind::health, &Player::health, 90, 100}}) {
        CAPTURE(static_cast<int>(kind));
        CAPTURE(before);
        auto world = testing::fixture();
        auto &player = world->get_player();
        player.health = player.mana = 60;
        player.*value = before;
        const auto other = kind == GiftKind::mana ? &Player::health : &Player::mana;
        const Vec2 at = player.body.position + Vec2{30, 0};
        world->add_gift({.kind = kind, .position = at});
        world->take_gifts();
        CHECK(player.*value == after);
        CHECK(player.*other == 60);
        CHECK(world->gifts().empty());
        REQUIRE(world->moments().size() == 1);
        CHECK(world->moments()[0].kind == MomentKind::gift);
        CHECK(world->moments()[0].gift == kind);
        CHECK(world->moments()[0].at == at);
        player.*value = before;
        world->take_gifts();
        CHECK(player.*value == before);
        CHECK(world->moments().size() == 1);
    }
}

TEST_CASE("a gift stays for later while the player's bar is full (#478)") {
    for (const auto &[kind, value] :
         {std::pair{GiftKind::mana, &Player::mana}, {GiftKind::health, &Player::health}}) {
        CAPTURE(static_cast<int>(kind));
        auto world = testing::fixture();
        auto &player = world->get_player();
        player.health = player.max_health;
        player.mana = player.max_mana;
        world->add_gift({.kind = kind, .position = player.body.position});
        world->take_gifts();
        CHECK(world->gifts().size() == 1);
        CHECK(world->moments().empty());
        player.*value -= 1;
        world->take_gifts();
        CHECK(world->gifts().empty());
        CHECK(world->moments().size() == 1);
    }
}

TEST_CASE("the text of a gift names what it gives (#478)") {
    CHECK(traits_of(GiftKind::mana).taken_text == "+30 MANA");
    CHECK(traits_of(GiftKind::health).taken_text == "+25 HEALTH");
    for (const auto kind : {GiftKind::mana, GiftKind::health})
        CHECK(traits_of(kind).taken_text.starts_with(
            "+" + std::to_string(static_cast<int>(traits_of(kind).amount)) + " "));
}

TEST_CASE("a gift the player does not touch, or a dead player touches, stays (#478)") {
    auto world = testing::fixture();
    world->set_after_death(AfterDeath::wait);
    auto &player = world->get_player();
    player.mana = 10;
    const float reach = Pickups::radius + player.body.radius;
    world->add_gift({.kind = GiftKind::mana, .position = player.body.position + Vec2{reach + 1, 0}});
    world->take_gifts();
    CHECK(world->gifts().size() == 1);
    player.body.position.x += 2;
    world->end_round(DeathCause::arrow, {1, 0});
    world->take_gifts();
    CHECK(world->gifts().size() == 1);
    CHECK(player.mana == 10);
}

TEST_CASE("a tick of the game takes the gift under the player (#478)") {
    auto world = world_of(42);
    auto &player = world->get_player();
    player.health = 50;
    const auto laid = placed(*world);
    world->add_gift({.kind = GiftKind::health, .position = player.body.position});
    GameTick tick;
    const TickInput input;
    Vec2 aim{};
    TickContext context{*world, input, aim};
    tick.run(context);
    CHECK(placed(*world) == laid);
    CHECK(player.health == doctest::Approx(75).epsilon(0.001));
}

TEST_CASE("a seed always lays the same gifts, and another seed other ones (#478)") {
    const auto first = placed(*world_of(42));
    CHECK(first.size() > 10);
    CHECK(placed(*world_of(42)) == first);
    CHECK(placed(*world_of(43)) != first);
    const Grid grid;
    int shared = 0, same = 0;
    for (int row = 0; row < 1600; ++row)
        for (int column = 0; column < 1600; ++column)
            if (const auto one = dead_end_at(grid, 42, {row, column}))
                if (const auto other = dead_end_at(grid, 43, {row, column})) {
                    ++shared;
                    same += one->gift == other->gift;
                }
    CAPTURE(shared);
    CHECK(shared > 3);
    CHECK_MESSAGE(same < shared, "two seeds give a dead end they share the same gift each time");
}

TEST_CASE("two of three dead ends hold a gift, one of three of those health, and nothing else does (#478)") {
    const Grid grid;
    int ends = 0, mana = 0, health = 0, wrong = 0;
    for (int row = 0; row < 960; ++row)
        for (int column = 0; column < 960; ++column) {
            const auto end = dead_end_at(grid, 9, {row, column});
            int ways = 0;
            for (const auto &[y, x] : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}})
                ways += grid.terrain_cell(9, row + y, column + x) == 0;
            wrong += end.has_value() != (grid.terrain_cell(9, row, column) == 0 && ways == 1);
            if (!end)
                continue;
            ++ends;
            mana += end->gift == GiftKind::mana;
            health += end->gift == GiftKind::health;
        }
    CHECK(wrong == 0);
    CAPTURE(ends);
    REQUIRE(ends > 800);
    CHECK(double(mana + health) / ends == doctest::Approx(2.0 / 3).epsilon(0.08));
    CHECK(double(health) / (mana + health) == doctest::Approx(1.0 / 3).epsilon(0.12));
}

TEST_CASE("a gift does not depend on the window that is loaded (#478)") {
    auto world = world_of(42);
    const Vec2 home = world->get_player().body.position;
    const auto start = placed(*world);
    const auto first_corner = world->window_corner();
    for (const Vec2 away : {Vec2{4000, 0}, Vec2{-4800, 3200}, Vec2{0, -5600}}) {
        CAPTURE(away.x);
        CAPTURE(away.y);
        go_to(*world, home + away);
        const auto moved = placed(*world);
        const auto shared = inside(start, world->window_corner());
        CHECK(moved != start);
        CHECK(shared.size() >= 5);
        CHECK(inside(moved, first_corner) == shared);
    }
    go_to(*world, home);
    REQUIRE(world->window_corner() == first_corner);
    CHECK(placed(*world) == start);
}

TEST_CASE("a taken gift stays away after its part of the maze was unloaded, until the next round (#478)") {
    auto world = world_of(42);
    auto &player = world->get_player();
    const Vec2 home = player.body.position;
    const auto all = placed(*world);
    const auto gift = world->gifts().front();
    player.body.position = gift.position;
    player.*traits_of(gift.kind).value -= traits_of(gift.kind).amount;
    world->take_gifts();
    auto left = all;
    left.erase({gift.dead_end->row, gift.dead_end->column, gift.kind});
    REQUIRE(left.size() + 1 == all.size());
    CHECK(placed(*world) == left);
    const auto corner = world->window_corner();
    go_to(*world, home + Vec2{40000, 0});
    REQUIRE(inside(all, world->window_corner()).empty());
    go_to(*world, home);
    REQUIRE(world->window_corner() == corner);
    CHECK(placed(*world) == left);
    world->reset();
    CHECK(placed(*world) == all);
}

TEST_CASE("a gift that lies outside a dead end keeps its place in the maze as the window shifts (#478)") {
    auto world = world_of(42);
    const Vec2 home = world->get_player().body.position;
    world->add_gift({.kind = GiftKind::health, .position = home, .lasts = 900, .ticks_left = 450});
    go_to(*world, home + Vec2{4000, 0});
    const auto gift = std::ranges::find_if(world->gifts(), [](const Gift &each) { return !each.dead_end; });
    REQUIRE(gift != world->gifts().end());
    CHECK(gift->position + world->world_offset() == home);
    CHECK(gift->ticks_left == 450);
    world->reset();
    CHECK(std::ranges::all_of(world->gifts(), [](const Gift &each) { return each.dead_end.has_value(); }));
}

TEST_CASE("the second of two gifts under the player stays when the first fills the bar (#478)") {
    auto world = testing::fixture();
    auto &player = world->get_player();
    player.mana = 80;
    player.health = 80;
    for (const auto kind : {GiftKind::mana, GiftKind::mana, GiftKind::health})
        world->add_gift({.kind = kind, .position = player.body.position});
    world->take_gifts();
    CHECK(player.mana == 100);
    CHECK(player.health == 100);
    REQUIRE(world->gifts().size() == 1);
    CHECK(world->gifts()[0].kind == GiftKind::mana);
    CHECK(world->moments().size() == 2);
    player.mana = 40;
    world->take_gifts();
    CHECK(player.mana == 70);
    CHECK(world->gifts().empty());
}

TEST_CASE("only the bar a gift fills decides whether it stays, also when that bar is past its most (#478)") {
    for (const auto &[kind, own, other] : {std::tuple{GiftKind::mana, &Player::mana, &Player::health},
                                           std::tuple{GiftKind::health, &Player::health, &Player::mana}}) {
        CAPTURE(static_cast<int>(kind));
        for (const float filled : {100.f, 120.f}) {
            CAPTURE(filled);
            auto world = testing::fixture();
            auto &player = world->get_player();
            player.*own = filled;
            player.*other = 10;
            world->add_gift({.kind = kind, .position = player.body.position});
            world->take_gifts();
            CHECK(world->gifts().size() == 1);
            CHECK(world->moments().empty());
            CHECK(player.*own == filled);
            CHECK(player.*other == 10);
            player.*own = 10;
            player.*other = 100;
            world->take_gifts();
            CHECK(world->gifts().empty());
            CHECK(player.*own == 10 + traits_of(kind).amount);
        }
    }
}

TEST_CASE("a player who waits on a mana gift with a full bar takes it with the first shot (#478)") {
    auto world = world_of(42);
    auto &player = world->get_player();
    player.cooldown = 0;
    const auto laid = world->gifts().size();
    world->add_gift({.kind = GiftKind::mana, .position = player.body.position});
    for (int i = 0; i < 40; ++i)
        play_tick(*world);
    CHECK(world->gifts().size() == laid + 1);
    CHECK(player.mana == 100);
    play_tick(*world, {.shoot = true});
    REQUIRE(world->bolts_shot() == 1);
    CHECK(world->gifts().size() == laid);
    CHECK(player.mana == 100);
}

TEST_CASE("a gift left lying at a full bar is not taken: it is there again when its part reloads (#478)") {
    auto world = world_of(42);
    auto &player = world->get_player();
    const Vec2 home = player.body.position;
    const auto all = placed(*world);
    const auto gift = world->gifts().front();
    player.body.position = gift.position;
    world->take_gifts();
    CHECK(world->taken_gifts().empty());
    go_to(*world, home + Vec2{40000, 0});
    go_to(*world, home);
    CHECK(placed(*world) == all);
    player.body.position = gift.position;
    player.*traits_of(gift.kind).value = 10;
    world->take_gifts();
    CHECK(player.*traits_of(gift.kind).value == 10 + traits_of(gift.kind).amount);
    CHECK(world->taken_gifts() == std::vector{*gift.dead_end});
}

TEST_CASE("health taken in a tick counts against an arrow that hits in that tick (#478)") {
    for (const bool gift : {true, false}) {
        CAPTURE(gift);
        auto world = world_of(42);
        world->set_after_death(AfterDeath::wait);
        auto &player = world->get_player();
        player.health = 5;
        if (gift)
            world->add_gift({.kind = GiftKind::health, .position = player.body.position});
        world->add_arrow(player.body.position - Vec2{40, 0}, {60, 0});
        play_tick(*world);
        CHECK((world->round_over() == nullptr) == gift);
        CHECK(player.health == doctest::Approx(gift ? 20 : 0).epsilon(0.001));
    }
}

TEST_CASE("every gift of the maze lies on open ground with one way out, wherever the player is (#478)") {
    for (const std::uint32_t seed : {1u, 42u, 2026u}) {
        CAPTURE(seed);
        auto world = world_of(seed);
        const Vec2 home = world->get_player().body.position;
        for (const Vec2 away : {Vec2{}, Vec2{-40000, -24000}, Vec2{24000, 40000}}) {
            CAPTURE(away.x);
            if (away != Vec2{})
                go_to(*world, home + away);
            int inner = 0;
            for (const auto &gift : world->gifts()) {
                const auto cell = Grid::cell_of(gift.position);
                REQUIRE(cell.row >= 0);
                CHECK(world->grid().cell(cell.row, cell.column) == 0);
                if (cell.row == 0 || cell.column == 0 || cell.row == Grid::rows - 1 ||
                    cell.column == Grid::columns - 1)
                    continue;
                ++inner;
                int ways = 0;
                for (const auto &[y, x] : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}})
                    ways += world->grid().cell(cell.row + y, cell.column + x) == 0;
                CHECK(ways == 1);
            }
            CHECK(inner > 5);
        }
    }
}
