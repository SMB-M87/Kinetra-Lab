#include "dotio/application.h"
#include "dotio/entities/crates.h"
#include "dotio/entities/pickups.h"
#include "dotio/frame/tick.h"
#include "dotio/moments.h"
#include "dotio/navigation/route.h"
#include "dotio/simulation.h"
#include "dotio/testing/worlds.h"

#include <kinetra/view/camera.h>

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

std::vector<Gift> dropped(const Simulation &world) {
    std::vector<Gift> result;
    for (const auto &gift : world.gifts())
        if (!gift.dead_end)
            result.push_back(gift);
    return result;
}

void kill(Simulation &world, Vec2 at) {
    testing::wake(world, 0, at).hits_remaining = 1;
    world.add_bolt(at - Vec2{40, 0}, {40, 0});
    world.update_bolts(1);
    REQUIRE_FALSE(world.get_enemies()[0].is_active);
}

std::size_t crate_with(const Simulation &world, bool gift) {
    const auto &crates = world.get_objects();
    const auto found = std::ranges::find_if(
        crates, [&](const Crates::Crate &crate) { return crate.gift.has_value() == gift; });
    REQUIRE(found != crates.end());
    return std::size_t(found - crates.begin());
}

void strike(Simulation &world, std::size_t crate) {
    const Vec2 at = world.get_objects()[crate].body.position;
    world.add_bolt(at - Vec2{40, 0}, {30, 0});
    world.update_bolts(1);
    for (const auto &bolt : world.get_bolts())
        REQUIRE_FALSE(bolt.is_active);
}

std::unique_ptr<Simulation> crate_world(std::uint32_t seed = 42) {
    auto world = world_of(seed);
    for (auto &enemy : world->get_enemies())
        enemy.is_active = false;
    return world;
}

using CrateCell = std::tuple<int, int, bool>;
std::set<CrateCell> crate_cells(const Simulation &world) {
    std::set<CrateCell> result;
    for (const auto &crate : world.get_objects())
        result.insert({crate.row, crate.column, crate.gift.has_value()});
    return result;
}

void wait(Simulation &world, int ticks, float mana) {
    for (int i = 0; i < ticks; ++i) {
        world.get_player().mana = mana;
        world.take_gifts();
    }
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
    CHECK(taken_text(GiftKind::mana) == "+30 MANA");
    CHECK(taken_text(GiftKind::health) == "+25 HEALTH");
    CHECK(taken_text(GiftKind::mana, 2) == "+60 MANA");
    CHECK(taken_text(GiftKind::health, 3) == "+75 HEALTH");
    for (const auto kind : {GiftKind::mana, GiftKind::health})
        CHECK(taken_text(kind).starts_with("+" + std::to_string(static_cast<int>(traits_of(kind).amount)) +
                                           " "));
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
    for (int row = 0; row < 1600 && (shared <= 3 || same == shared); ++row)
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

TEST_CASE("a kill leaves a gift where the enemy fell as often as the difficulty says, on top of its bonus "
          "(#478)") {
    for (const auto &preset : difficulty_presets) {
        CAPTURE(preset.name);
        CHECK(preset.kill_gift_chance == (preset.name == "EASY" ? 0.3f : 0.25f));
        auto world = testing::fixture();
        world->settings() = preset;
        const Vec2 at{1250, 1150};
        const int kills = 6000;
        int given = 0, health = 0;
        for (int i = 0; i < kills; ++i) {
            world->get_player().health = 50;
            const auto before = world->gifts().size();
            kill(*world, at);
            CHECK(world->get_player().health == 60);
            if (world->gifts().size() == before)
                continue;
            REQUIRE(world->gifts().size() == before + 1);
            const auto &gift = world->gifts().back();
            CHECK(gift.position == at);
            CHECK(gift.lasts == 900);
            CHECK(gift.ticks_left == 900);
            CHECK_FALSE(gift.dead_end);
            ++given;
            health += gift.kind == GiftKind::health;
        }
        CHECK(double(given) / kills == doctest::Approx(preset.kill_gift_chance).epsilon(0.08));
        CHECK(double(health) / given == doctest::Approx(1.0 / 3).epsilon(0.12));
        CHECK(world->round_kills() == kills);
    }
}

TEST_CASE("a hit that does not kill, or a bolt after the player's death, leaves no gift (#478)") {
    auto world = testing::fixture();
    world->set_after_death(AfterDeath::wait);
    world->settings().kill_gift_chance = 1;
    const Vec2 at{1250, 1150};
    testing::wake(*world, 0, at).hits_remaining = 2;
    world->add_bolt(at - Vec2{100, 0}, {100, 0});
    world->update_bolts(1);
    CHECK(world->gifts().empty());
    kill(*world, at);
    CHECK(world->gifts().size() == 1);
    world->end_round(DeathCause::arrow, {1, 0});
    kill(*world, at);
    CHECK(world->gifts().size() == 1);
}

TEST_CASE(
    "a dropped gift can be taken for 15 seconds and is gone on its tick, those of the maze stay (#478)") {
    CHECK(Pickups::ticks_per_second == int(Application::real_time_ups));
    for (const bool dead : {false, true}) {
        CAPTURE(dead);
        auto world = world_of(42);
        world->set_after_death(AfterDeath::wait);
        world->settings().kill_gift_chance = 1;
        const auto laid = placed(*world);
        const Vec2 at = world->get_player().body.position;
        kill(*world, at);
        REQUIRE(dropped(*world).size() == 1);
        if (dead)
            world->end_round(DeathCause::arrow, {1, 0});
        CHECK(dropped(*world)[0].share_left() == 1);
        for (int tick = 1; tick < 15 * 60; ++tick) {
            play_tick(*world);
            REQUIRE(dropped(*world).size() == 1);
            REQUIRE(dropped(*world)[0].ticks_left == 900 - tick);
        }
        CHECK(dropped(*world)[0].share_left() == 1.f / 900);
        play_tick(*world);
        CHECK(dropped(*world).empty());
        CHECK(placed(*world) == laid);
    }
}

TEST_CASE("a dropped gift is still there for the player on its last tick (#478)") {
    auto world = testing::fixture();
    auto &player = world->get_player();
    player.mana = 20;
    world->add_gift(
        {.kind = GiftKind::mana, .position = player.body.position, .lasts = 900, .ticks_left = 1});
    world->take_gifts();
    CHECK(player.mana == 50);
}

TEST_CASE("a dropped gift outside the loaded window is gone (#478)") {
    auto world = world_of(42);
    const Vec2 home = world->get_player().body.position;
    world->add_gift({.kind = GiftKind::mana, .position = home, .lasts = 900, .ticks_left = 900});
    go_to(*world, home + Vec2{4000, 0});
    CHECK(dropped(*world).size() == 1);
    go_to(*world, home + Vec2{12000, 0});
    CHECK(dropped(*world).empty());
    go_to(*world, home);
    CHECK(dropped(*world).empty());
}

TEST_CASE("one of three crates is cracked, by the seed and the cell, and one of three of those holds health "
          "(#478)") {
    int cracked = 0, health = 0, changed = 0;
    const int cells = 9000;
    for (int cell = 0; cell < cells; ++cell) {
        const math::GridEntry at{18 + 32 * (cell / 100 - 45), 18 + 32 * (cell % 100 - 50)};
        const auto gift = crate_gift(42, at);
        CHECK(gift == crate_gift(42, at));
        cracked += gift.has_value();
        health += gift == GiftKind::health;
        changed += gift != crate_gift(43, at);
    }
    CHECK(double(cracked) / cells == doctest::Approx(1.0 / 3).epsilon(0.05));
    CHECK(double(health) / cracked == doctest::Approx(1.0 / 3).epsilon(0.08));
    CHECK(changed > cells / 4);
}

TEST_CASE("a cracked crate breaks after two bolts of the player and leaves its gift there (#478)") {
    auto world = crate_world();
    const auto index = crate_with(*world, true);
    const auto crate = world->get_objects()[index];
    const auto count = world->get_objects().size();
    CHECK(crate.gift == crate_gift(42, {crate.row, crate.column}));
    for (int arrow = 0; arrow < 3; ++arrow) {
        world->add_arrow(crate.body.position - Vec2{40, 0}, {30, 0});
        world->update_arrows(1, false);
    }
    strike(*world, index);
    CHECK(world->get_objects().size() == count);
    CHECK(world->get_objects()[index].body.velocity.x > crate.body.velocity.x);
    CHECK(dropped(*world).empty());
    strike(*world, index);
    CHECK(world->get_objects().size() == count - 1);
    REQUIRE(dropped(*world).size() == 1);
    const auto gift = dropped(*world)[0];
    CHECK(gift.kind == crate.gift);
    CHECK(gift.position == crate.body.position);
    CHECK(gift.lasts == 900);
    CHECK(gift.ticks_left == 900);
}

TEST_CASE("a crate without cracks takes any number of bolts, and a dead player's bolts break none (#478)") {
    auto world = crate_world();
    world->set_after_death(AfterDeath::wait);
    const auto count = world->get_objects().size();
    const auto whole = crate_with(*world, false), cracked = crate_with(*world, true);
    for (int i = 0; i < 6; ++i)
        strike(*world, whole);
    world->end_round(DeathCause::arrow, {1, 0});
    for (int i = 0; i < 3; ++i)
        strike(*world, cracked);
    CHECK(world->get_objects().size() == count);
    CHECK(dropped(*world).empty());
}

TEST_CASE("a broken crate stays away after its part of the maze was unloaded, until the next round (#478)") {
    auto world = crate_world();
    const Vec2 home = world->get_player().body.position;
    const auto corner = world->window_corner();
    const auto all = crate_cells(*world);
    const auto index = crate_with(*world, true);
    const auto crate = world->get_objects()[index];
    strike(*world, index);
    strike(*world, index);
    auto left = all;
    left.erase({crate.row, crate.column, true});
    REQUIRE(left.size() + 1 == all.size());
    CHECK(crate_cells(*world) == left);
    go_to(*world, home + Vec2{40000, 0});
    go_to(*world, home);
    REQUIRE(world->window_corner() == corner);
    CHECK(crate_cells(*world) == left);
    const auto next = crate_with(*world, true);
    strike(*world, next);
    world->reset();
    CHECK(crate_cells(*world) == all);
    CHECK(
        std::ranges::all_of(world->get_objects(), [](const Crates::Crate &each) { return each.hits == 0; }));
    CHECK(world->get_objects().back().body.position == crate.body.position);
}

TEST_CASE("the crates of a seed lie where they lay before gifts: in the middle of each part of the maze "
          "(#478)") {
    for (const std::uint32_t seed : {1u, 42u, 9u}) {
        auto world = world_of(seed);
        for (const Vec2 away : {Vec2{}, Vec2{4000, -4800}}) {
            if (away != Vec2{})
                go_to(*world, world->get_player().body.position + world->world_offset() + away);
            const auto corner = world->window_corner();
            std::set<std::pair<int, int>> expected, lying;
            for (int row = 6; row < Grid::rows - 6; ++row)
                for (int column = 6; column < Grid::columns - 6; ++column)
                    if (((row + corner.row) & 31) == 18 && ((column + corner.column) & 31) == 18 &&
                        world->grid().cell(row, column) == 0)
                        expected.insert({row + corner.row, column + corner.column});
            for (const auto &crate : world->get_objects()) {
                lying.insert({crate.row, crate.column});
                CHECK(crate.body.position ==
                      Grid::center_of({crate.row - corner.row, crate.column - corner.column}));
            }
            CHECK(expected.size() > 3);
            CHECK(lying == expected);
        }
    }
}

TEST_CASE("the gifts of kills draw no number that the maze, the spawns or the enemies use (#478)") {
    const auto after = [](float chance) {
        auto application = std::make_unique<Application>(42, Difficulty::hard);
        auto &world = application->simulation();
        world.settings().kill_gift_chance = chance;
        application->debug = application->invulnerable = true;
        kinetra::Camera2D camera;
        camera.viewport = {1280, 720};
        camera.pixels_per_unit = initial_zoom;
        std::vector<Vec2> places;
        std::size_t most = 0;
        for (int frame = 0; frame < 2400; ++frame) {
            const Vec2 from = world.get_player().body.position;
            const Enemy *nearest = nullptr;
            for (const auto &enemy : world.get_enemies())
                if (enemy.is_active && !enemy.frozen &&
                    (!nearest || kinetra::length(enemy.body.position - from) <
                                     kinetra::length(nearest->body.position - from)))
                    nearest = &enemy;
            Commands commands;
            commands.shoot = nearest != nullptr;
            commands.aim = to_world(nearest ? nearest->body.position : from);
            world.get_player().mana = world.get_player().health = 100;
            application->advance(1.0 / 60, commands, camera);
            most = std::max(most, dropped(world).size());
        }
        for (const auto &enemy : world.get_enemies())
            if (enemy.is_active)
                places.push_back(enemy.body.position);
        for (const auto &crate : world.get_objects())
            places.push_back(crate.body.position);
        return std::tuple{places, world.round_kills(), most};
    };
    const auto [with_places, with_kills, with_gifts] = after(1);
    const auto [without_places, without_kills, without_gifts] = after(0);
    CHECK(with_kills > 5);
    CHECK(with_gifts > 0);
    CHECK(without_gifts == 0);
    CHECK(with_kills == without_kills);
    CHECK(with_places == without_places);
}

TEST_CASE("mana under 10 for 8 seconds brings one mana gift, and nothing sooner (#478)") {
    auto world = world_of(42);
    wait(*world, 479, 9.9f);
    CHECK(dropped(*world).empty());
    wait(*world, 1, 10);
    wait(*world, 479, 0);
    CHECK(dropped(*world).empty());
    wait(*world, 1, 0);
    REQUIRE(dropped(*world).size() == 1);
    const auto gift = dropped(*world)[0];
    CHECK(gift.kind == GiftKind::mana);
    CHECK(gift.lasts == 900);
    CHECK(gift.ticks_left == 900);
    auto rich = world_of(42);
    wait(*rich, 2000, 10);
    CHECK(dropped(*rich).empty());
}

TEST_CASE("emergency aid comes at most once in 45 seconds, and a new round starts its count again (#478)") {
    auto world = world_of(42);
    const auto drops = [&](int ticks) {
        int count = 0;
        for (int i = 0; i < ticks; ++i) {
            wait(*world, 1, 0);
            count += std::ranges::any_of(world->gifts(), [](const Gift &gift) {
                return !gift.dead_end && gift.ticks_left == Pickups::dropped_ticks;
            });
        }
        return count;
    };
    CHECK(drops(480) == 1);
    CHECK(drops(45 * 60 - 1) == 0);
    CHECK(drops(1) == 1);
    CHECK(drops(300) == 0);
    world->reset();
    CHECK(drops(479) == 0);
    CHECK(drops(1) == 1);
}

TEST_CASE("emergency aid lies 4 to 6 cells of walking away, on open floor beside every crate (#478)") {
    std::set<std::pair<float, float>> places;
    for (std::uint32_t seed = 1; seed <= 40; ++seed) {
        CAPTURE(seed);
        auto world = world_of(seed);
        world->reset();
        const Vec2 from = world->get_player().body.position;
        wait(*world, 480, 0);
        REQUIRE(dropped(*world).size() == 1);
        const Vec2 at = dropped(*world)[0].position;
        const auto cell = Grid::cell_of(at);
        CHECK(world->grid().cell(cell.row, cell.column) == 0);
        CHECK(Grid::center_of(cell) == at);
        Vec2 last = from;
        float walked = 0;
        for (const auto &point : plan_route(world->grid(), from, at)) {
            walked += kinetra::length(point - last);
            last = point;
        }
        CHECK(kinetra::length(at - last) < 1);
        CHECK(walked >= 4 * Grid::cell_size - 1);
        CHECK(walked <= 8 * Grid::cell_size);
        CHECK(kinetra::length(at - from) <= 6 * Grid::cell_size + 1);
        for (const auto &crate : world->get_objects())
            CHECK(kinetra::length(crate.body.position - at) >= crate.body.radius + Pickups::radius);
        places.insert({at.x - from.x, at.y - from.y});
    }
    CHECK(places.size() > 15);
}

TEST_CASE("emergency aid lies on no crate and on no other gift, and waits 8 seconds more for a free place "
          "(#478)") {
    auto world = testing::walled_world();
    testing::carve(world->grid(), 150, 145, 150, 150);
    const auto crate = world->get_objects().front();
    for (const int column : {145, 146})
        world->add_gift({.kind = GiftKind::health, .position = testing::cell_center(150, column)});
    const auto aid = [&] {
        return std::ranges::count_if(world->gifts(), [](const Gift &gift) { return gift.runs_out(); });
    };
    wait(*world, 1000, 0);
    CHECK(aid() == 0);

    auto beside = testing::walled_world();
    const auto cell = Grid::cell_of(crate.body.position);
    testing::carve(beside->grid(), cell.row, cell.column, cell.row, cell.column + 4);
    beside->get_player().body.position = testing::cell_center(cell.row, cell.column + 4);
    wait(*beside, 480, 0);
    CHECK(dropped(*beside).empty());
    beside->get_player().body.position = testing::cell_center(cell.row, cell.column);
    wait(*beside, 479, 0);
    CHECK(dropped(*beside).empty());
    wait(*beside, 1, 0);
    CHECK(dropped(*beside).size() == 1);
}

TEST_CASE("emergency aid never lies behind a wall the player cannot pass, and none comes where no place is "
          "left (#478)") {
    auto world = testing::walled_world();
    auto &grid = world->grid();
    testing::carve(grid, 142, 150, 147, 150);
    wait(*world, 480, 0);
    CHECK(dropped(*world).empty());
    testing::carve(grid, 150, 146, 150, 150);
    wait(*world, 480, 0);
    REQUIRE(dropped(*world).size() == 1);
    CHECK(dropped(*world)[0].position == testing::cell_center(150, 146));
    auto dead = testing::walled_world();
    testing::carve(dead->grid(), 150, 146, 150, 150);
    dead->set_after_death(AfterDeath::wait);
    dead->end_round(DeathCause::arrow, {1, 0});
    wait(*dead, 1000, 0);
    CHECK(dropped(*dead).empty());
}

TEST_CASE("a player who keeps firing on an empty bar gets aid and can fetch it, one who holds fire gets none "
          "(#478)") {
    for (const bool firing : {true, false}) {
        CAPTURE(firing);
        auto world = testing::walled_world();
        testing::carve(world->grid(), 150, 140, 150, 150);
        auto &player = world->get_player();
        player.mana = 0;
        for (int tick = 1; tick < 8 * 60; ++tick)
            play_tick(*world, {.shoot = firing});
        CHECK(dropped(*world).empty());
        play_tick(*world, {.shoot = firing});
        REQUIRE(dropped(*world).size() == (firing ? 1 : 0));
        if (!firing)
            continue;
        const float before = player.mana;
        player.body.position = dropped(*world)[0].position;
        world->take_gifts();
        CHECK(player.mana == before + 30);
        CHECK(dropped(*world).empty());
        CHECK(world->taken_gifts().empty());
    }
}

TEST_CASE("emergency aid lies 4, 5 or 6 cells down a corridor, each of them at times, and never nearer or "
          "farther (#478)") {
    auto world = testing::walled_world();
    testing::carve(world->grid(), 150, 135, 150, 150);
    std::set<int> cells;
    for (int round = 0; round < 60; ++round) {
        world->get_player().body.position = testing::cell_center(150, 150);
        wait(*world, 480, 0);
        REQUIRE(dropped(*world).size() == 1);
        const auto cell = Grid::cell_of(dropped(*world)[0].position);
        CHECK(cell.row == 150);
        cells.insert(150 - cell.column);
        wait(*world, 45 * 60, 100);
    }
    CHECK(cells == std::set{4, 5, 6});
}

TEST_CASE("a pushed crate leaves its gift where it broke, and lies at its own place again in the next round "
          "(#478)") {
    auto world = crate_world();
    const auto index = crate_with(*world, true);
    const auto laid = world->get_objects()[index];
    strike(*world, index);
    for (int tick = 0; tick < 20; ++tick)
        world->update_objects(1);
    const Vec2 pushed = world->get_objects()[index].body.position;
    REQUIRE(kinetra::length(pushed - laid.body.position) > 1);
    strike(*world, index);
    REQUIRE(dropped(*world).size() == 1);
    CHECK(dropped(*world)[0].position == pushed);
    world->reset();
    CHECK(dropped(*world).empty());
    const auto again = std::ranges::find_if(world->get_objects(), [&](const Crates::Crate &crate) {
        return crate.row == laid.row && crate.column == laid.column;
    });
    REQUIRE(again != world->get_objects().end());
    CHECK(again->body.position == laid.body.position);
    CHECK(again->body.velocity == Vec2{});
    CHECK(again->gift == laid.gift);
}

TEST_CASE("of three bolts in one tick two break a cracked crate and the third flies on, and the crate covers "
          "the enemy behind it (#478)") {
    auto world = crate_world();
    world->settings().kill_gift_chance = 0;
    const auto index = crate_with(*world, true);
    const auto count = world->get_objects().size();
    const Vec2 at = world->get_objects()[index].body.position;
    auto &enemy = testing::wake(*world, 0, at + Vec2{48, 0});
    enemy.hits_remaining = 2;
    for (int bolt = 0; bolt < 2; ++bolt)
        world->add_bolt(at - Vec2{40, 0}, {120, 0});
    world->update_bolts(1);
    CHECK(world->get_objects().size() == count - 1);
    CHECK(dropped(*world).size() == 1);
    CHECK(enemy.hits_remaining == 2);
    world->add_bolt(at - Vec2{40, 0}, {120, 0});
    world->update_bolts(1);
    CHECK(enemy.hits_remaining == 1);
    CHECK(dropped(*world).size() == 1);

    auto three = crate_world();
    for (int bolt = 0; bolt < 3; ++bolt)
        three->add_bolt(at - Vec2{40, 0}, {30, 0});
    three->update_bolts(1);
    int flying = 0;
    for (const auto &bolt : three->get_bolts())
        flying += bolt.is_active;
    CHECK(flying == 1);
    CHECK(dropped(*three).size() == 1);
}

TEST_CASE("enemies that fall in one tick each leave their gift at their own place (#478)") {
    auto world = testing::fixture();
    world->add_enemy({850, 550}, {550, 550}, 8);
    world->get_enemies()[1].initialize();
    world->settings().kill_gift_chance = 1;
    const std::set<std::pair<float, float>> places{{1250, 1150}, {1250, 2150}};
    std::size_t slot = 0;
    for (const auto &[x, y] : places) {
        testing::wake(*world, slot++, {x, y}).hits_remaining = 1;
        world->add_bolt(Vec2{x, y} - Vec2{40, 0}, {40, 0});
    }
    world->update_bolts(1);
    CHECK(world->round_kills() == 2);
    std::set<std::pair<float, float>> lying;
    for (const auto &gift : world->gifts())
        lying.insert({gift.position.x, gift.position.y});
    CHECK(lying == places);
}

TEST_CASE(
    "a crate keeps its first hit while the window shifts, and a broken one stays away in negative cells "
    "too (#478)") {
    auto world = crate_world();
    const Vec2 home = world->get_player().body.position;
    const Vec2 away = home - Vec2{12800, 12800};
    go_to(*world, away);
    const auto corner = world->window_corner();
    REQUIRE(corner.row < 0);
    REQUIRE(corner.column < 0);
    const auto all = crate_cells(*world);
    for (const auto &crate : world->get_objects())
        CHECK(crate.gift == crate_gift(42, {crate.row, crate.column}));
    const auto &crates = world->get_objects();
    const auto found = std::ranges::find_if(crates, [](const Crates::Crate &crate) {
        return crate.gift && crate.row < 0 && crate.column < 0 && crate.body.position.x > 5000 &&
               crate.body.position.x < 11000;
    });
    REQUIRE(found != crates.end());
    const math::GridEntry struck{found->row, found->column};
    const auto index_of = [&] {
        return std::size_t(std::ranges::find_if(crates,
                                                [&](const Crates::Crate &crate) {
                                                    return crate.row == struck.row &&
                                                           crate.column == struck.column;
                                                }) -
                           crates.begin());
    };
    strike(*world, index_of());
    go_to(*world, away + Vec2{3200, 0});
    REQUIRE(world->window_corner() != corner);
    REQUIRE(index_of() < crates.size());
    CHECK(crates[index_of()].hits == 1);
    strike(*world, index_of());
    CHECK(index_of() == crates.size());
    REQUIRE(dropped(*world).size() == 1);
    CHECK(kinetra::length(dropped(*world)[0].position -
                          Grid::center_of({struck.row - world->window_corner().row,
                                           struck.column - world->window_corner().column})) < 1);
    go_to(*world, home + Vec2{40000, 0});
    go_to(*world, away);
    auto left = all;
    left.erase({struck.row, struck.column, true});
    REQUIRE(world->window_corner() == corner);
    CHECK(crate_cells(*world) == left);
}

TEST_CASE(
    "a broken crate comes back at its own place when the player dies far from it and the next round starts "
    "at once (#478)") {
    auto world = crate_world();
    const auto &crates = world->get_objects();
    const auto index = crate_with(*world, true);
    const auto crate = crates[index];
    strike(*world, index);
    strike(*world, index);
    const Vec2 view{100, 100}, loaded{1500, 1500};
    const auto cell = Grid::cell_of(crate.body.position);
    const int row = std::clamp(cell.row, 50, 100), column = cell.column > 77 ? 50 : 100;
    const Vec2 far = testing::cell_center(row, column);
    auto &player = world->get_player();
    player.body.position = far;
    world->stream_enemies(far, view, view, loaded);
    testing::carve(world->grid(), row, column, row, column);
    player.health = 1;
    auto &enemy = testing::wake(*world, 0, far + Vec2{20, 0});
    testing::enter(enemy, testing::AiState::kamikaze);
    GameTick game;
    for (int tick = 0; tick < 3 && world->reset_count() == 0; ++tick) {
        Vec2 aim = far;
        const TickInput input;
        TickContext context{*world, input, aim};
        game.run(context);
    }
    REQUIRE(world->reset_count() == 1);
    world->stream_enemies(crate.body.position, view, view, loaded);
    const auto back = std::ranges::find_if(crates, [&](const Crates::Crate &each) {
        return each.row == crate.row && each.column == crate.column;
    });
    CHECK((back == crates.end() || back->body.position == crate.body.position));
}
