#include "dotio/entities/ally.h"
#include "dotio/entities/cages.h"
#include "dotio/entities/crates.h"
#include "dotio/entities/pickups.h"
#include "dotio/frame/snapshots.h"
#include "dotio/moments.h"
#include "dotio/simulation.h"
#include "dotio/testing/worlds.h"

#include <kinetra/simulation/collision_grid.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace dotio;
using dotio::testing::AiState;
using dotio::testing::cell_center;
using kinetra::Vec2;

namespace {
void live(Simulation &world, int ticks) {
    for (int tick = 0; tick < ticks; ++tick) {
        if (tick % 3 == 0) {
            testing::decision_tick(world);
            world.ally().tick();
        }
        testing::enemy_update(world);
        world.ally().update(1);
        world.update_bolts(1);
        world.update_arrows(1, false);
    }
}

void quiet(Simulation &world) {
    for (auto &enemy : world.get_enemies())
        enemy.is_active = false;
}

std::unique_ptr<Simulation> seeded(std::uint32_t seed = 42) {
    auto world = std::make_unique<Simulation>();
    world->initialize(seed);
    return world;
}

std::unique_ptr<Simulation> open_field() {
    auto world = testing::fixture();
    quiet(*world);
    world->get_player().body.position = cell_center(20, 20);
    return world;
}

Enemy &target(Simulation &world, std::size_t slot, Vec2 at, int hits = 3) {
    if (slot >= world.get_enemies().next())
        world.add_enemy(at, world.get_player().body.position, 8);
    auto &enemy = testing::wake(world, slot, at);
    enemy.reset();
    enemy.hits_remaining = hits;
    return enemy;
}

int bolts_in(Tracker<Bolt> &bolts) {
    int active = 0;
    for (const auto &bolt : bolts)
        active += bolt.is_active;
    return active;
}

int count(const Simulation &world, MomentKind kind) {
    return int(std::ranges::count(world.moments(), kind, &Moment::kind));
}

bool in_wall(const Simulation &world, const Ally &ally) {
    auto body = ally.body;
    kinetra::collide_grid(body, world.grid().collision_view());
    return kinetra::length(body.position - ally.body.position) > 0.5f;
}

void shoot_at_ally(Simulation &world) {
    world.add_arrow(world.ally().body.position - Vec2{60, 0}, {60, 0});
    world.update_arrows(1, false);
}
}

TEST_CASE("a cage stands in every dead end of the loaded maze without a gift, and nowhere else (#480)") {
    for (const std::uint32_t seed : {7u, 42u, 2001u}) {
        CAPTURE(seed);
        auto world = seeded(seed);
        std::vector<math::GridEntry> empty;
        for (int row = 0; row < Grid::rows; ++row)
            for (int column = 0; column < Grid::columns; ++column)
                if (const auto end = dead_end_at(world->grid(), seed, {row, column}); end && !end->gift)
                    empty.push_back(end->cell);
        const auto &cages = world->cages().all();
        REQUIRE(cages.size() == empty.size());
        CHECK(cages.size() >= 3);
        for (std::size_t i = 0; i < cages.size(); ++i) {
            CHECK(cages[i].cell == empty[i]);
            CHECK(cages[i].position == Grid::center_of(empty[i]));
            CHECK_FALSE(cages[i].opened);
            CHECK(std::ranges::none_of(world->gifts(),
                                       [&](const Gift &gift) { return gift.position == cages[i].position; }));
        }
    }
}

TEST_CASE("the player's touch frees the ally of a cage, which follows from there (#480)") {
    for (const float off : {-0.5f, 0.5f}) {
        CAPTURE(off);
        auto world = seeded();
        const auto cage = world->cages().all().front();
        auto &ally = world->ally();
        CHECK(ally.is<Held>());
        CHECK_FALSE(ally.is_active);
        auto &player = world->get_player();
        player.body.position = cage.position + Vec2{Cages::radius + player.body.radius + off, 0};
        ally.tick();
        CHECK(ally.is<Follow>() == (off < 0));
        CHECK(ally.is_active == (off < 0));
        CHECK(world->cages().all().front().opened == (off < 0));
        CHECK(count(*world, MomentKind::ally_freed) == (off < 0));
        if (off > 0)
            continue;
        CHECK(ally.body.position == cage.position);
        CHECK(ally.hits_left() == Ally::full_hits);
        CHECK(ally.health() == 1);
    }
}

TEST_CASE("a freed cage stays empty until the next round, also when its place loads again (#480)") {
    auto world = seeded();
    const auto cell = world->cages().all().front().cell;
    const auto shown = [&] {
        const auto &cages = world->cages().all();
        const auto found = std::ranges::find(cages, cell, &Cage::cell);
        return found == cages.end() ? std::string("gone") : std::string(found->opened ? "empty" : "closed");
    };
    CHECK(shown() == "closed");
    world->get_player().body.position = world->cages().all().front().position;
    world->ally().tick();
    CHECK(shown() == "empty");
    world->ally().leave();
    world->ally().tick();
    CHECK(world->ally().is<Held>());
    const auto step = [&](float cells) {
        world->get_player().body.position =
            cell_center(77, 77) + Vec2{cells * Grid::cell_size, cells * Grid::cell_size};
        world->stream_around_player();
    };
    for (int i = 0; i < 12; ++i)
        step(32);
    CHECK(shown() == "gone");
    for (int i = 0; i < 12; ++i)
        step(-32);
    CHECK(shown() == "empty");
    world->reset();
    CHECK(shown() == "closed");
    CHECK(world->cages().opened().empty());
}

TEST_CASE("while an ally lives every other cage stays closed and says so, then the next one opens (#480)") {
    auto world = seeded();
    quiet(*world);
    const auto first = world->cages().all()[0], second = world->cages().all()[1];
    auto &ally = world->ally();
    world->get_player().body.position = first.position;
    ally.tick();
    REQUIRE(ally.is<Follow>());
    world->clear_moments();
    ally.tick();
    CHECK(world->moments().empty());
    world->get_player().body.position = second.position;
    ally.tick();
    CHECK_FALSE(world->cages().all()[1].opened);
    REQUIRE(count(*world, MomentKind::cage_closed) == 1);
    CHECK(world->moments().front().at == second.position);
    for (int hit = 0; hit < Ally::full_hits; ++hit)
        ally.hit();
    CHECK(ally.is<Fall>());
    world->clear_moments();
    ally.tick();
    CHECK(count(*world, MomentKind::cage_closed) == 0);
    CHECK_FALSE(world->cages().all()[1].opened);
    live(*world, 33);
    CHECK(ally.is<Follow>());
    CHECK(ally.hits_left() == Ally::full_hits);
    CHECK(world->cages().all()[1].opened);
    CHECK(world->cages().opened().size() == 2);
}

TEST_CASE(
    "a cage does not free its ally after the player's death, and a new round starts without one (#480)") {
    auto world = seeded();
    world->set_after_death(AfterDeath::wait);
    const auto cage = world->cages().all().front();
    world->get_player().body.position = cage.position;
    world->end_round(DeathCause::arrow, {1, 0});
    world->ally().tick();
    CHECK(world->ally().is<Held>());
    CHECK_FALSE(world->cages().all().front().opened);
    world->continue_round();
    world->get_player().body.position = cage.position;
    world->ally().tick();
    CHECK(world->ally().is<Follow>());
    world->add_ally_bolt(cage.position, {1, 0});
    world->reset();
    CHECK(world->ally().is<Held>());
    CHECK_FALSE(world->ally().is_active);
    CHECK(bolts_in(world->get_ally_bolts()) == 0);
}

TEST_CASE("an ally goes from held to follow, fight, follow and fall, and back to held (#480)") {
    auto world = open_field();
    auto &ally = world->ally();
    CHECK(std::string(ally.label()) == "HELD");
    ally.free(cell_center(20, 19));
    CHECK(std::string(ally.label()) == "FOLLOW");
    ally.tick();
    CHECK(ally.is<Follow>());
    auto &enemy = target(*world, 0, cell_center(20, 24));
    ally.tick();
    CHECK(std::string(ally.label()) == "FIGHT");
    CHECK(ally.standing());
    enemy.is_active = false;
    ally.tick();
    CHECK(ally.is<Follow>());
    for (int hit = 0; hit < Ally::full_hits; ++hit) {
        CHECK(ally.standing());
        ally.hit();
    }
    CHECK(std::string(ally.label()) == "FALL");
    CHECK_FALSE(ally.standing());
    CHECK(ally.is_active);
    const auto fell = ally.body.position;
    for (int tick = 1; tick < Fall::ticks; ++tick)
        ally.update(1);
    CHECK(ally.is<Fall>());
    CHECK(ally.body.position == fell);
    ally.update(1);
    CHECK(ally.is<Held>());
    CHECK_FALSE(ally.is_active);
}

TEST_CASE(
    "an ally follows round the corners of a corridor one cell wide and stops beside the player (#480)") {
    auto world = testing::walled_world();
    auto &grid = world->grid();
    testing::carve(grid, 150, 146, 150, 150);
    testing::carve(grid, 146, 146, 150, 146);
    testing::carve(grid, 146, 146, 146, 150);
    quiet(*world);
    auto &ally = world->ally();
    ally.free(cell_center(146, 150));
    int ticks = 0;
    for (; ticks < 900 && kinetra::length(ally.body.position - cell_center(150, 150)) > Ally::beside;
         ticks += 3) {
        const auto before = ally.body.position;
        live(*world, 3);
        CHECK(kinetra::length(ally.body.position - before) < 20);
        CHECK_FALSE(in_wall(*world, ally));
    }
    CHECK(ticks > 200);
    CHECK(ticks < 400);
    live(*world, 120);
    CHECK(kinetra::length(ally.body.velocity) < 0.1f);
    const auto away = kinetra::length(ally.body.position - world->get_player().body.position);
    CHECK(away > ally.body.radius + world->get_player().body.radius);
    CHECK(away <= Ally::beside);
}

TEST_CASE("an ally walks faster than the player, so it catches up in a long corridor (#480)") {
    auto world = testing::walled_world();
    testing::carve(world->grid(), 150, 100, 150, 150);
    quiet(*world);
    auto &player = world->get_player();
    player.body.position = cell_center(150, 116);
    auto &ally = world->ally();
    ally.free(cell_center(150, 110));
    const auto behind = [&] { return player.body.position.x - ally.body.position.x; };
    const float start = behind();
    player.heading = {1, 0};
    for (int tick = 0; tick < 600; ++tick) {
        player.update(1);
        world->grid().handle_grid_collision(player);
        if (tick % 3 == 0)
            ally.tick();
        ally.update(1);
    }
    REQUIRE(player.body.position.x > cell_center(150, 136).x);
    CHECK(behind() > 0);
    CHECK(behind() < start - 200);
}

TEST_CASE("an ally keeps up with a player who walks through the maze, over window shifts (#480)") {
    auto world = seeded(2001);
    quiet(*world);
    auto &player = world->get_player();
    auto &ally = world->ally();
    ally.free(player.body.position);
    std::mt19937 random(5);
    std::vector<Vec2> way;
    int shifts = 0;
    float farthest = 0;
    for (int tick = 0; tick < 12000; ++tick) {
        if (way.empty()) {
            const auto cell = Grid::cell_of(player.body.position);
            const auto goal = world->grid().generate_grid_entry({cell.row + 4, cell.column + 4}, random);
            way = plan_route(world->grid(), player.body.position, Grid::center_of(goal));
            if (way.empty())
                way.push_back(player.body.position);
        }
        const auto offset = way.front() - player.body.position;
        player.heading = kinetra::length(offset) > 0 ? kinetra::normalized(offset) : Vec2{};
        if (kinetra::length(offset) < 30)
            way.erase(way.begin());
        player.update(1);
        const auto shift = world->stream_around_player();
        if (kinetra::length(shift) > 0) {
            ++shifts;
            way.clear();
        }
        world->grid().handle_grid_collision(player);
        if (tick % 3 == 0)
            ally.tick();
        const auto before = ally.body.position;
        ally.update(1);
        REQUIRE(kinetra::length(ally.body.position - before) < 10);
        REQUIRE_FALSE(in_wall(*world, ally));
        farthest = std::max(farthest, kinetra::length(ally.body.position - player.body.position));
    }
    CHECK(shifts >= 2);
    CHECK(farthest < 4 * Grid::cell_size);
}

TEST_CASE("an ally that has lost the player stands beside it again, never in a wall (#480)") {
    SUBCASE("the player is more than twelve cells away") {
        for (const float cells : {11.9f, 12.1f}) {
            CAPTURE(cells);
            auto world = open_field();
            auto &ally = world->ally();
            ally.free(cell_center(20, 20));
            world->get_player().body.position += Vec2{cells * Grid::cell_size, 0};
            ally.tick();
            CHECK((ally.body.position == world->get_player().body.position) == (cells > 12));
        }
    }
    SUBCASE("no way leads to the player") {
        auto world = testing::walled_world();
        testing::carve(world->grid(), 146, 150, 146, 150);
        quiet(*world);
        world->ally().free(cell_center(146, 150));
        world->ally().tick();
        CHECK(world->ally().body.position == world->get_player().body.position);
    }
    SUBCASE("the ally's place is no longer loaded") {
        auto world = seeded();
        quiet(*world);
        world->ally().free(world->get_player().body.position + Vec2{800, 0});
        world->stream_enemies(world->get_player().body.position, {40, 40}, {180, 180}, {250, 250});
        REQUIRE(in_wall(*world, world->ally()));
        world->ally().tick();
        CHECK(world->ally().body.position == world->get_player().body.position);
        CHECK_FALSE(in_wall(*world, world->ally()));
    }
}

TEST_CASE("an ally shoots at the nearest enemy it sees, once in three seconds (#480)") {
    auto world = open_field();
    auto &ally = world->ally();
    ally.free(cell_center(20, 20));
    auto &grid = world->grid();
    for (int row = 18; row <= 22; ++row)
        grid.set_cell(row, 18, 1);
    target(*world, 0, cell_center(20, 17));
    target(*world, 1, cell_center(20, 24));
    target(*world, 2, cell_center(20, 26));
    target(*world, 3, cell_center(21, 20)).frozen = true;
    const auto *seen = ally.nearest_enemy();
    REQUIRE(seen == &world->get_enemies()[1]);
    std::vector<int> shots;
    for (int tick = 0; tick < 600; ++tick) {
        if (tick % 3 == 0)
            ally.tick();
        if (bolts_in(world->get_ally_bolts()) > 0) {
            shots.push_back(tick);
            CHECK(kinetra::normalized(world->get_ally_bolts()[shots.size() - 1].body.velocity).x > 0.99f);
            for (auto &bolt : world->get_ally_bolts())
                bolt.is_active = false;
        }
        ally.update(1);
    }
    CHECK(shots == std::vector{3, 183, 363, 543});
    CHECK(ally.facing().x > 0.99f);
    CHECK(bolts_in(world->get_bolts()) == 0);
}

TEST_CASE("an ally sees no enemy more than eight cells away (#480)") {
    for (const float cells : {7.9f, 8.1f}) {
        auto world = open_field();
        world->ally().free(cell_center(20, 20));
        target(*world, 0, cell_center(20, 20) + Vec2{cells * Grid::cell_size, 0});
        CHECK((world->ally().nearest_enemy() != nullptr) == (cells < 8));
    }
}

TEST_CASE("an ally's bolt takes one hit, and its kill counts and drops, without the player's bonus (#480)") {
    for (const bool own : {true, false})
        for (const bool elite : {false, true}) {
            CAPTURE(own);
            CAPTURE(elite);
            auto world = open_field();
            world->settings().kill_gift_chance = 1;
            auto &player = world->get_player();
            player.health = player.mana = 40;
            const auto at = cell_center(25, 25);
            auto &enemy = target(*world, 0, at);
            enemy.set_elite(elite);
            testing::enter(enemy, AiState::recover);
            enemy.hits_remaining = 2;
            const auto shoot = [&] {
                if (own)
                    world->add_bolt(at - Vec2{60, 0}, {60, 0});
                else
                    world->add_ally_bolt(at - Vec2{60, 0}, {60, 0});
                world->update_bolts(1);
            };
            shoot();
            CHECK(enemy.hits_remaining == 1);
            CHECK(count(*world, MomentKind::enemy_hit) == 1);
            CHECK(world->round_kills() == 0);
            shoot();
            CHECK_FALSE(enemy.is_active);
            CHECK(count(*world, MomentKind::kill) == 1);
            CHECK(world->round_kills() == 1);
            CHECK(player.kills == 2);
            CHECK(player.health == (own ? 80 : 40));
            CHECK(player.mana == (own ? 80 : 40));
            REQUIRE(world->gifts().size() == 1);
            CHECK(world->gifts().front().large == elite);
        }
}

TEST_CASE("an ally's bolt passes through the player and only pushes a cracked crate (#480)") {
    auto world = seeded();
    quiet(*world);
    const auto &crates = world->get_objects();
    const auto cracked =
        std::ranges::find_if(crates, [](const auto &crate) { return crate.gift.has_value(); });
    REQUIRE(cracked != crates.end());
    testing::open_map(world->grid());
    const auto at = cracked->body.position;
    auto &player = world->get_player();
    player.body.position = at - Vec2{100, 0};
    const auto many = crates.size();
    for (int shot = 0; shot < 4; ++shot) {
        world->add_ally_bolt(player.body.position - Vec2{60, 0}, {150, 0});
        world->update_bolts(1);
        CHECK(bolts_in(world->get_ally_bolts()) == 0);
    }
    CHECK(crates.size() == many);
    CHECK(world->crates().broken().empty());
    CHECK(std::ranges::none_of(crates, [](const auto &crate) { return crate.hits > 0; }));
    CHECK(std::ranges::any_of(crates, [](const auto &crate) { return crate.body.velocity.x > 1; }));
    CHECK(player.health == 100);
}

TEST_CASE("the player's bolts pass through an ally (#480)") {
    auto world = open_field();
    auto &ally = world->ally();
    ally.free(cell_center(20, 22));
    auto &enemy = target(*world, 0, cell_center(20, 24));
    world->add_bolt(cell_center(20, 20), {500, 0});
    world->update_bolts(1);
    CHECK(enemy.hits_remaining == 2);
    CHECK(ally.hits_left() == Ally::full_hits);
}

TEST_CASE("an arrow stops at an ally, which falls at the tenth (#480)") {
    auto world = open_field();
    auto &ally = world->ally();
    ally.free(cell_center(20, 25));
    for (int hit = 1; hit <= 10; ++hit) {
        CHECK(ally.standing());
        shoot_at_ally(*world);
        CHECK(ally.hits_left() == 10 - hit);
        CHECK(ally.health() == doctest::Approx(float(10 - hit) / 10));
        for (const auto &arrow : world->get_arrows())
            CHECK_FALSE(arrow.is_active);
    }
    CHECK(ally.is<Fall>());
    CHECK(count(*world, MomentKind::ally_fallen) == 1);
    CHECK(world->moments().front().at == ally.body.position);
    world->add_arrow(ally.body.position - Vec2{60, 0}, {60, 0});
    world->update_arrows(1, false);
    CHECK(world->get_arrows()[10].is_active);
    CHECK(ally.is<Fall>());
}

TEST_CASE("an arrow hits what it meets first: the ally, the player, a wall or a crate (#480)") {
    const auto start = cell_center(20, 15);
    const auto hit_by = [&](auto &&arrange) {
        auto world = open_field();
        world->ally().free(cell_center(20, 20));
        world->get_player().body.position = cell_center(20, 22);
        arrange(*world);
        world->add_arrow(start, {1000, 0});
        world->update_arrows(1, false);
        CHECK_FALSE(world->get_arrows()[0].is_active);
        return std::pair{Ally::full_hits - world->ally().hits_left(), int(100 - world->get_player().health)};
    };
    CHECK(hit_by([](Simulation &) {}) == std::pair{1, 0});
    CHECK(hit_by([](Simulation &world) { world.get_player().body.position = cell_center(20, 18); }) ==
          std::pair{0, 10});
    CHECK(hit_by([](Simulation &world) { world.grid().set_cell(20, 18, 1); }) == std::pair{0, 0});
    CHECK(hit_by([](Simulation &world) { world.ally().leave(); }) == std::pair{0, 10});
}

TEST_CASE("arrows no longer hurt an ally after the player's death, but still stop at it (#480)") {
    auto world = open_field();
    world->set_after_death(AfterDeath::wait);
    world->ally().free(cell_center(20, 25));
    world->end_round(DeathCause::arrow, {1, 0});
    for (int hit = 0; hit <= Ally::full_hits; ++hit)
        shoot_at_ally(*world);
    CHECK(world->ally().hits_left() == Ally::full_hits);
    for (const auto &arrow : world->get_arrows())
        CHECK_FALSE(arrow.is_active);
}

TEST_CASE("enemies of every kind aim at the player, not at an ally, and pass through it unharmed (#480)") {
    for (const bool elite : {false, true})
        for (const auto state : {AiState::attack, AiState::kamikaze}) {
            CAPTURE(elite);
            CAPTURE(testing::name(state));
            const auto run = [&](bool with_ally) {
                auto world = open_field();
                auto &enemy = target(*world, 0, cell_center(20, 25));
                enemy.set_elite(elite);
                testing::enter(enemy, state);
                if (with_ally)
                    world->ally().free(cell_center(20, 25));
                for (int tick = 0; tick < 30; ++tick) {
                    if (tick % 3 == 0)
                        testing::decision_tick(*world);
                    testing::enemy_update(*world);
                }
                CHECK(world->ally().hits_left() == Ally::full_hits);
                CHECK(enemy.is_active);
                return std::pair{enemy.body.position, world->get_arrows()[0].body.velocity};
            };
            CHECK(run(true) == run(false));
        }
}

TEST_CASE("an ally that follows leaves a gift at most once in 45 seconds, half of the times (#480)") {
    auto world = open_field();
    auto &ally = world->ally();
    ally.free(cell_center(20, 20));
    CHECK(ally.gift_wait() == 45 * 60);
    int health = 0, dropped = 0;
    const int turns = 400;
    for (int turn = 0; turn < turns; ++turn) {
        std::size_t before = world->gifts().size();
        for (int tick = 0; tick < 45 * 60; ++tick) {
            ally.tick();
            CHECK_MESSAGE(world->gifts().size() == before, "a gift before 45 seconds had passed");
            before = world->gifts().size();
            ally.update(1);
        }
        ally.tick();
        CHECK(ally.gift_wait() == 45 * 60);
        if (world->gifts().size() == before)
            continue;
        ++dropped;
        const auto &gift = world->gifts().back();
        CHECK(gift.position == ally.body.position);
        CHECK(gift.lasts == 15 * 60);
        CHECK_FALSE(gift.large);
        health += gift.kind == GiftKind::health;
    }
    CHECK(double(dropped) / turns == doctest::Approx(0.5).epsilon(0.15));
    CHECK(double(health) / dropped == doctest::Approx(1.0 / 3).epsilon(0.25));
}

TEST_CASE("an ally leaves no gift while it fights, nor after the player's death (#480)") {
    for (const bool fights : {false, true}) {
        CAPTURE(fights);
        auto world = open_field();
        world->set_after_death(AfterDeath::wait);
        auto &ally = world->ally();
        ally.free(cell_center(20, 20));
        for (int tick = 0; tick < 45 * 60; ++tick)
            ally.update(1);
        REQUIRE(ally.gift_wait() == 0);
        if (fights)
            target(*world, 0, cell_center(20, 23));
        else
            world->end_round(DeathCause::arrow, {1, 0});
        for (int i = 0; i < 20; ++i)
            ally.tick();
        CHECK(ally.gift_wait() == 0);
        CHECK(world->gifts().empty());
    }
}

TEST_CASE(
    "the drawn places of an ally and its bolts come before the player's bolts, which stay last (#480)") {
    auto world = seeded();
    const auto objects = moving_objects(*world);
    const auto from_end = [&](std::size_t back) { return objects[objects.size() - back]; };
    CHECK(from_end(20) == &world->get_bolts()[0]);
    CHECK(from_end(1) == &world->get_bolts()[19]);
    CHECK(std::ranges::count(objects, static_cast<StaticObject *>(&world->ally())) == 1);
    for (auto &bolt : world->get_ally_bolts())
        CHECK(std::ranges::count(objects, static_cast<StaticObject *>(&bolt)) == 1);
}

TEST_CASE("the draws of an ally take no number that spawns, enemies or other gifts use (#480)") {
    const auto drawn = [](bool with_ally) {
        auto world = seeded();
        world->settings().kill_gift_chance = 0.5f;
        std::vector<std::pair<Vec2, float>> result;
        for (int i = 0; i < 40; ++i) {
            if (with_ally)
                world->drop_ally_gift({100, 100}, 0.5f);
            quiet(*world);
            Enemy *spawned = nullptr;
            while (!spawned) {
                world->stream_enemies(world->get_player().body.position, {640, 360}, {5120, 2880},
                                      {7680, 4320}, 1);
                for (auto &enemy : world->get_enemies())
                    if (enemy.is_active)
                        spawned = &enemy;
            }
            result.emplace_back(spawned->body.position, spawned->fear);
            spawned->hits_remaining = 1;
            world->add_bolt(spawned->body.position - Vec2{10, 0}, {10, 0});
            world->update_bolts(1);
            const auto &gifts = world->gifts();
            if (!gifts.empty() && gifts.back().position == result.back().first)
                result.emplace_back(gifts.back().position, gifts.back().kind == GiftKind::health);
        }
        return result;
    };
    CHECK(drawn(true) == drawn(false));
}
