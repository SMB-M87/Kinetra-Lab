#include "dotio/application.h"
#include "dotio/simulation.h"
#include "dotio/snapshot.h"
#include "dotio/testing/worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

using namespace dotio::testing;

namespace {
using dotio::Simulation;

constexpr kinetra::Vec2 normal{640, 360}, active{5760, 3240}, retained{8000, 4500};
constexpr float frame = 0.25f;
constexpr std::size_t attempts_per_spawn = 8;
constexpr std::size_t capacity = 666;

struct Table {
    std::vector<bool> filled;
    std::vector<std::uint64_t> generations;

    std::size_t count() const { return std::size_t(std::count(filled.begin(), filled.end(), true)); }
};

Table table_of(Simulation &world) {
    Table table;
    for (const auto &enemy : world.get_enemies()) {
        table.filled.push_back(enemy.is_active);
        table.generations.push_back(enemy.generation());
    }
    return table;
}

std::size_t spawned_between(const Table &before, const Table &after) {
    std::size_t spawned = 0;
    for (std::size_t slot = 0; slot < after.filled.size(); ++slot)
        spawned += after.filled[slot] && after.generations[slot] != before.generations[slot];
    return spawned;
}

std::size_t gone_between(const Table &before, const Table &after) {
    std::size_t gone = 0;
    for (std::size_t slot = 0; slot < after.filled.size(); ++slot)
        gone += before.filled[slot] &&
                (!after.filled[slot] || after.generations[slot] != before.generations[slot]);
    return gone;
}

void stream(Simulation &world, float seconds) {
    world.stream_enemies(world.get_player().body.position, normal, active, retained, seconds);
}

void park(Simulation &world, std::size_t slot, kinetra::Vec2 offset, bool frozen = true) {
    auto &enemy = world.get_enemies()[slot];
    enemy.body.position = world.get_player().body.position + offset;
    enemy.is_active = true;
    enemy.frozen = frozen;
}

kinetra::Vec2 parking(std::size_t slot) {
    return {active.x + 100 + float(slot), 0};
}

std::unique_ptr<Simulation> late_round(std::size_t enemies) {
    auto world = std::make_unique<Simulation>();
    world->initialize(42, dotio::Difficulty::legendary);
    world->settings().first_hunter_seconds = 1e9f;
    stream(*world, 0);
    open_map(world->grid());
    stream(*world, 300);
    REQUIRE(world->get_enemies().get_capacity() == capacity);
    for (auto &enemy : world->get_enemies())
        enemy.is_active = false;
    for (std::size_t slot = 0; slot < enemies; ++slot)
        park(*world, slot, parking(slot));
    return world;
}

std::size_t spawns_in(Simulation &world, float seconds) {
    std::size_t spawned = 0;
    for (int at = 0; float(at) * frame < seconds; ++at) {
        const auto before = table_of(world);
        stream(world, frame);
        spawned += spawned_between(before, table_of(world));
    }
    return spawned;
}

void stream_until_due(Simulation &world) {
    const auto before = world.settings().spawn_rate_multiplier;
    world.settings().spawn_rate_multiplier = 1000;
    stream(world, 1);
    world.settings().spawn_rate_multiplier = before;
}

std::string state_of(const Simulation &world) {
    std::ostringstream out;
    world.store(out);
    return out.str();
}

}

TEST_CASE("a full enemy table around a player who stays keeps the pace of a table with room (#1411)") {
    const auto with_room = late_round(100);
    const auto full = late_round(capacity);
    const auto expected = spawns_in(*with_room, 60);
    const auto spawned = spawns_in(*full, 60);
    CAPTURE(expected);
    CAPTURE(spawned);
    CHECK(expected > 60);
    CHECK(double(spawned) > 0.85 * double(expected));
    CHECK(double(spawned) < 1.15 * double(expected));
}

TEST_CASE(
    "the frozen enemies farthest from the player make room, the lowest slot at equal distances (#1411)") {
    const auto world = late_round(capacity);
    for (std::size_t slot = 0; slot < capacity; ++slot)
        park(*world, slot, {active.x + 100, 0});
    const std::vector<std::size_t> farther{500, 90, 301}, nearest{0, 1, 2};
    for (const auto slot : farther)
        park(*world, slot, {active.x + 1000, 0});
    for (const auto slot : nearest)
        park(*world, slot, {active.x + 50, 0});
    const auto before = table_of(*world);
    stream_until_due(*world);
    const auto after = table_of(*world);
    CHECK(gone_between(before, after) == attempts_per_spawn);
    for (const auto slot : std::vector<std::size_t>{3, 4, 5, 6, 7, 90, 301, 500}) {
        CAPTURE(slot);
        CHECK((!after.filled[slot] || after.generations[slot] != before.generations[slot]));
    }
}

TEST_CASE("an enemy that is not frozen, or is back in the activity area, never makes room (#1411)") {
    const auto world = late_round(capacity);
    constexpr std::size_t parked = 5;
    for (std::size_t slot = 0; slot < capacity - parked; ++slot)
        park(*world, slot, slot % 2 ? kinetra::Vec2{active.x + 1000, 0} : kinetra::Vec2{active.x - 10, 0},
             slot % 2 == 0);
    auto before = table_of(*world);
    stream_until_due(*world);
    auto after = table_of(*world);
    CHECK(gone_between(before, after) == parked);
    for (std::size_t slot = 0; slot < capacity - parked; ++slot)
        REQUIRE((after.filled[slot] && after.generations[slot] == before.generations[slot]));

    for (std::size_t slot = 0; slot < capacity; ++slot)
        park(*world, slot, {active.x - 10, 0}, false);
    before = table_of(*world);
    stream_until_due(*world);
    after = table_of(*world);
    CHECK(gone_between(before, after) == 0);
    CHECK(after.count() == capacity);
}

TEST_CASE("no enemy makes room before the table has been full in the round (#1411)") {
    const auto world = late_round(capacity - 1);
    world->settings().spawn_spacing = 1e6f;
    for (int due = 0; due < 20; ++due) {
        const auto before = table_of(*world);
        stream_until_due(*world);
        REQUIRE(gone_between(before, table_of(*world)) == 0);
    }
    park(*world, capacity - 1, parking(capacity - 1));
    stream_until_due(*world);
    CHECK(table_of(*world).count() == capacity - attempts_per_spawn);
    stream_until_due(*world);
    CHECK_MESSAGE(table_of(*world).count() == capacity - attempts_per_spawn,
                  "a spawn that found no place costs no further enemies");

    world->reset();
    open_map(world->grid());
    for (std::size_t slot = 0; slot + 1 < capacity; ++slot)
        park(*world, slot, parking(slot));
    stream_until_due(*world);
    CHECK_MESSAGE(table_of(*world).count() == capacity - 1, "a new round starts as if never full");
}

TEST_CASE("a restored round whose table has been full goes on as the round does (#1411)") {
    const auto world = late_round(capacity);
    stream_until_due(*world);
    for (std::size_t slot = 0; slot < capacity; ++slot)
        if (!world->get_enemies()[slot].is_active && slot % 2)
            park(*world, slot, parking(slot));
    const auto again = std::make_unique<Simulation>();
    again->initialize(1);
    std::istringstream in(state_of(*world));
    again->restore(in);
    spawns_in(*world, 20);
    spawns_in(*again, 20);
    CHECK(again->fingerprint() == world->fingerprint());
    CHECK(state_of(*again) == state_of(*world));
}

TEST_CASE("a selected enemy that makes room is no longer selected, also when its slot is reused (#1411)") {
    dotio::Application application(42, dotio::Balance(dotio::Difficulty::legendary));
    auto &world = application.simulation();
    stream(world, 0);
    open_map(world.grid());
    stream(world, 300);
    for (std::size_t slot = 0; slot < capacity; ++slot)
        park(world, slot, parking(slot));
    park(world, 0, {active.x + 2000, 0});
    const auto generation = world.get_enemies()[0].generation();
    application.select_enemy(dotio::to_world(world.get_enemies()[0].body.position));
    REQUIRE(application.selected_enemy() == &world.get_enemies()[0]);
    for (int due = 0; due < 20; ++due)
        stream_until_due(world);
    CHECK(world.get_enemies()[0].is_active);
    CHECK(world.get_enemies()[0].generation() > generation);
    CHECK(application.selected_enemy() == nullptr);
}

TEST_CASE("enemies on every side of the player make room by their straight distance (#1411)") {
    const auto world = late_round(capacity);
    const std::vector<kinetra::Vec2> farthest{{active.x + 900, active.y + 900},
                                              {-active.x - 900, active.y + 900},
                                              {active.x + 900, -active.y - 900},
                                              {-active.x - 900, -active.y - 900},
                                              {7500, 0},
                                              {-7500, 0},
                                              {5700, 4400},
                                              {-5700, -4400}};
    for (std::size_t slot = 0; slot < capacity; ++slot)
        park(*world, slot, slot % 2 ? kinetra::Vec2{0, active.y + 100} : kinetra::Vec2{-active.x - 700, 0});
    for (std::size_t i = 0; i < farthest.size(); ++i)
        park(*world, 100 + 70 * i, farthest[i]);
    const auto before = table_of(*world);
    stream_until_due(*world);
    const auto after = table_of(*world);
    CHECK(gone_between(before, after) == attempts_per_spawn);
    for (std::size_t i = 0; i < farthest.size(); ++i) {
        const auto slot = 100 + 70 * i;
        CAPTURE(slot);
        CHECK((!after.filled[slot] || after.generations[slot] != before.generations[slot]));
    }
}

TEST_CASE("an enemy exactly on the edge of the activity area is in play and never makes room (#1411)") {
    const auto world = late_round(capacity);
    const auto center = world->get_player().body.position;
    for (std::size_t slot = 0; slot < capacity; ++slot)
        park(*world, slot, slot % 2 ? kinetra::Vec2{active.x, 0} : kinetra::Vec2{0, -active.y});
    REQUIRE(world->get_enemies()[1].body.position.x - center.x == active.x);
    REQUIRE(center.y - world->get_enemies()[0].body.position.y == active.y);
    const auto before = table_of(*world);
    stream_until_due(*world);
    CHECK(gone_between(before, table_of(*world)) == 0);
}

TEST_CASE("room is topped up to the attempts of one spawn, not beyond them (#1411)") {
    for (const std::size_t killed : std::vector<std::size_t>{1, 3, 7, 8, 20}) {
        CAPTURE(killed);
        const auto world = late_round(capacity);
        world->settings().spawn_spacing = 1e6f;
        stream_until_due(*world);
        for (std::size_t slot = 0; slot < capacity; ++slot)
            park(*world, slot, parking(slot));
        for (std::size_t slot = 0; slot < killed; ++slot)
            world->get_enemies()[slot].is_active = false;
        stream_until_due(*world);
        CHECK(table_of(*world).count() == capacity - std::max(killed, attempts_per_spawn));
    }
}

TEST_CASE("a spawn into a full table is the spawn of a table whose farthest enemies were not there (#1411)") {
    const auto full = late_round(capacity), roomy = late_round(capacity);
    for (std::size_t slot = capacity - attempts_per_spawn; slot < capacity; ++slot)
        roomy->get_enemies()[slot].is_active = false;
    const auto before = table_of(*full);
    stream_until_due(*full);
    stream_until_due(*roomy);
    REQUIRE(spawned_between(before, table_of(*full)) == 1);
    CHECK(full->fingerprint() == roomy->fingerprint());
    for (std::size_t slot = 0; slot < capacity; ++slot) {
        const auto &spawned = full->get_enemies()[slot], &expected = roomy->get_enemies()[slot];
        REQUIRE(spawned.is_active == expected.is_active);
        if (spawned.is_active)
            REQUIRE(spawned.body.position == expected.body.position);
    }
}

TEST_CASE("a full table loses nobody while no spawn is due (#1411)") {
    const auto world = late_round(capacity);
    const auto before = table_of(*world);
    SUBCASE("no time passes") {
        world->settings().spawn_rate_multiplier = 1000;
        for (int call = 0; call < 5; ++call)
            stream(*world, 0);
    }
    SUBCASE("the spawn rate is zero") {
        world->settings().spawn_rate_multiplier = 0;
        for (int call = 0; call < 5; ++call)
            stream(*world, 10);
    }
    SUBCASE("as many enemies are near as the difficulty allows") {
        world->settings().active_spawn_limit = 0;
        for (int call = 0; call < 5; ++call)
            stream_until_due(*world);
    }
    CHECK(gone_between(before, table_of(*world)) == 0);
}

TEST_CASE("spawning resumes when a table full of enemies in play has a frozen one again (#1411)") {
    const auto world = late_round(capacity);
    for (std::size_t slot = 0; slot < capacity; ++slot)
        park(*world, slot, {active.x - 10, 0}, false);
    for (int due = 0; due < 3; ++due)
        stream_until_due(*world);
    REQUIRE(table_of(*world).count() == capacity);
    for (std::size_t slot = 0; slot < 2 * attempts_per_spawn; ++slot)
        park(*world, slot, parking(slot));
    const auto before = table_of(*world);
    stream_until_due(*world);
    CHECK(spawned_between(before, table_of(*world)) == 1);
}

TEST_CASE("a round begun after a full table starts as if never full, however it begins (#1411)") {
    const auto world = late_round(capacity);
    stream_until_due(*world);
    REQUIRE(table_of(*world).count() < capacity);
    SUBCASE("the player goes on from the end screen") {
        world->set_after_death(dotio::AfterDeath::wait);
        world->end_round(dotio::DeathCause::arrow, {1, 0});
        REQUIRE(world->round_over());
        world->continue_round();
    }
    SUBCASE("the round restarts at once") {
        world->set_after_death(dotio::AfterDeath::restart);
        world->end_round(dotio::DeathCause::arrow, {1, 0});
    }
    SUBCASE("the world is initialized again") {
        world->initialize(42, dotio::Difficulty::legendary);
    }
    REQUIRE(table_of(*world).count() == 0);
    stream(*world, 0);
    open_map(world->grid());
    world->settings().spawn_spacing = 1e6f;
    for (std::size_t slot = 0; slot + 1 < capacity; ++slot)
        park(*world, slot, parking(slot));
    stream_until_due(*world);
    CHECK(table_of(*world).count() == capacity - 1);
}

TEST_CASE(
    "frames of a full round spawn, count no kill for who made room, and go on from a snapshot (#1411)") {
    constexpr kinetra::Vec2 viewport{1280, 720};
    const dotio::FrameInput input{.commands = {}, .viewport = viewport, .steps = 6, .invulnerable = true};
    dotio::Application application(42, dotio::Balance(dotio::Difficulty::legendary));
    auto &world = application.simulation();
    application.run_frame(input);
    for (std::size_t slot = 0; slot < capacity; ++slot)
        park(world, slot, parking(slot));
    REQUIRE(table_of(world).count() == capacity);
    std::size_t spawned = 0;
    const auto run = [&](dotio::Application &played) {
        const auto before = table_of(played.simulation());
        played.run_frame(input);
        spawned += spawned_between(before, table_of(played.simulation()));
    };
    for (int at = 0; at < 100; ++at)
        run(application);
    CHECK(spawned > 0);
    CHECK(world.round_kills() == 0);
    CHECK(table_of(world).count() >= capacity - attempts_per_spawn);

    std::stringstream saved;
    dotio::store_snapshot(saved, application, 1);
    const auto restored = dotio::restored_snapshot(saved);
    for (int at = 0; at < 100; ++at) {
        run(application);
        run(*restored);
        REQUIRE(restored->fingerprint() == application.fingerprint());
    }
}

TEST_CASE("in a full round every enemy that spawns arrives at the tick it spawns, also in a slot that made "
          "room for it (#1411)") {
    constexpr std::uint64_t steps = 6;
    const dotio::FrameInput input{
        .commands = {}, .viewport = {1280, 720}, .steps = steps, .invulnerable = true};
    dotio::Application application(42, dotio::Balance(dotio::Difficulty::legendary));
    auto &world = application.simulation();
    application.run_frame(input);
    for (std::size_t slot = 0; slot < capacity; ++slot)
        park(world, slot, parking(slot));
    const auto arrivals = [&] {
        std::vector<std::optional<double>> passed;
        for (std::size_t slot = 0; slot < capacity; ++slot)
            passed.push_back(application.seconds_since_arrival(slot));
        return passed;
    };
    const double since_streaming =
        (double(steps) - 1 + application.interpolation()) * dotio::Application::tick_seconds;
    std::size_t in_a_taken_slot = 0;
    for (int at = 0; at < 600; ++at) {
        CAPTURE(at);
        const auto before = table_of(world);
        const auto then = arrivals();
        application.run_frame(input);
        const auto after = table_of(world);
        const auto now = arrivals();
        for (std::size_t slot = 0; slot < capacity; ++slot) {
            CAPTURE(slot);
            if (!after.filled[slot])
                continue;
            if (after.generations[slot] != before.generations[slot]) {
                in_a_taken_slot += before.filled[slot];
                REQUIRE(now[slot].has_value());
                CHECK(*now[slot] == doctest::Approx(since_streaming));
            } else if (before.filled[slot]) {
                REQUIRE(now[slot].has_value() == then[slot].has_value());
                if (then[slot])
                    CHECK(*now[slot] ==
                          doctest::Approx(*then[slot] + double(steps) * dotio::Application::tick_seconds));
            }
        }
    }
    CHECK(in_a_taken_slot > 0);
}
