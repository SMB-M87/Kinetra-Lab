// The end of a round at the player's death (#476 step 1): AfterDeath::wait keeps the round over
// with an inert player until continue_round(), and RoundEnd records the round. The restart mode's
// bit-for-bit equality with the old reset is the fingerprint case "a seeded run with deaths
// reproduces its recorded characterization in the restart mode" in dotio_tests.cpp.

#include "dotio/frame/tick.h"
#include "dotio/round.h"
#include "dotio/simulation.h"
#include "dotio/testing/worlds.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <memory>

using namespace dotio::testing;

namespace {
using dotio::AfterDeath;
using dotio::DeathCause;
using dotio::Simulation;

/// An easy world on an open arena, the player at rest in the middle of the resident window (so
/// a game tick does not stream it) and four dormant enemies far away, ending rounds by `mode`.
std::unique_ptr<Simulation> arena(AfterDeath mode) {
    auto world = std::make_unique<Simulation>(dotio::Difficulty::easy);
    open_map(world->grid());
    const auto center = cell_center(77, 77);
    world->set_player(dotio::Player(world.get(), center, 0));
    world->set_ghost(dotio::Player(world.get(), center, 0));
    world->get_player().cooldown = 0;
    for (std::size_t slot = 0; slot < 4; ++slot) {
        world->add_enemy(center + kinetra::Vec2{0, 3000}, center, 8);
        auto &enemy = world->get_enemies()[slot];
        enemy.initialize();
        enemy.is_active = false;
        enemy.frozen = true;
    }
    world->set_after_death(mode);
    return world;
}

/// Lets `seconds` of the round pass through Simulation::stream_enemies(), then opens the arena
/// again, which the residency of the stream had walled in from its seed's terrain.
void survive(Simulation &world, float seconds) {
    world.stream_enemies(world.get_player().body.position, {100, 100}, {200, 200}, {300, 300}, seconds);
    open_map(world.grid());
}

/// Shoots an arrow at the player from `distance` legacy pixels in direction `side`, which
/// reaches it within the update.
void shoot_arrow_at_player(Simulation &world, kinetra::Vec2 side, float distance = 100) {
    const auto player = world.get_player().body.position;
    world.add_arrow(player + side * distance, side * (-2 * distance));
}

/// Runs `ticks` game ticks with `input`, aiming at `aim`.
void run_ticks(Simulation &world, const dotio::TickInput &input, int ticks, kinetra::Vec2 aim = {}) {
    dotio::GameTick tick;
    for (int i = 0; i < ticks; ++i) {
        dotio::TickContext context{world, input, aim};
        tick.run(context);
    }
}

int active_bolts(Simulation &world) {
    int count = 0;
    for (const auto &bolt : world.get_bolts())
        count += bolt.is_active;
    return count;
}

/// Wakes a kamikaze in `slot` touching the player from direction `side`, and lets it decide.
void bump_kamikaze(Simulation &world, std::size_t slot, kinetra::Vec2 side) {
    auto &player = world.get_player();
    auto &enemy = wake(world, slot, player.body.position + side * 10.f);
    enemy.target = player.body.position;
    enter(enemy, AiState::kamikaze);
    enemy.invulnerable = false;
    enemy.tick();
}

const std::array<kinetra::Vec2, 4> sides{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
} // namespace

TEST_CASE("in the wait mode an arrow's lethal hit ends the round and the dying player is inert") {
    auto world = arena(AfterDeath::wait);
    auto &player = world->get_player();
    survive(*world, 2.5f);
    CHECK(world->survival_seconds() == doctest::Approx(2.5));
    player.health = 10;
    CHECK(world->round_over() == nullptr);
    shoot_arrow_at_player(*world, {1, 0});
    world->update_arrows(1, false);

    const auto *end = world->round_over();
    REQUIRE(end != nullptr);
    CHECK(end->cause == DeathCause::arrow);
    CHECK(end->from.x == doctest::Approx(1));
    CHECK(end->from.y == doctest::Approx(0));
    CHECK(end->numbers.seconds_survived == doctest::Approx(2.5));
    CHECK(world->reset_count() == 0);
    REQUIRE(world->last_round().has_value());
    CHECK(&*world->last_round() == end);
    const auto died_at = player.body.position;

    // The dying ticks: input moves and shoots nothing, another arrow and a kamikaze do no harm,
    // health does not regenerate and the round's time stands.
    shoot_arrow_at_player(*world, {0, 1});
    bump_kamikaze(*world, 0, {-1, 0});
    CHECK(world->get_enemies()[0].is_active);
    run_ticks(*world, {.heading = {1, 0}, .shoot = true}, 30, died_at + kinetra::Vec2{300, 0});
    survive(*world, 0.5f);
    CHECK(player.body.position == died_at);
    CHECK(active_bolts(*world) == 0);
    CHECK(player.health == 0);
    CHECK(world->survival_seconds() == doctest::Approx(2.5));
    CHECK(world->reset_count() == 0);
    REQUIRE(world->round_over() == end);
    CHECK(end->cause == DeathCause::arrow);

    // A bolt still in flight kills, but earns the dead player nothing.
    auto &target = wake(*world, 1, died_at + kinetra::Vec2{300, 0});
    target.hits_remaining = 1;
    const int kills_before = player.kills;
    world->add_bolt(died_at + kinetra::Vec2{250, 0}, {100, 0});
    world->update_bolts(1);
    CHECK_FALSE(target.is_active);
    CHECK(player.kills == kills_before);
    CHECK(player.health == 0);

    world->continue_round();
    CHECK(world->round_over() == nullptr);
    CHECK(world->reset_count() == 1);
    CHECK(player.health == player.max_health);
    CHECK(world->survival_seconds() == 0);
    // Continuing a round that runs does nothing.
    world->continue_round();
    CHECK(world->reset_count() == 1);
}

TEST_CASE("the round's end names its cause and the side the hit came from") {
    for (const auto side : sides) {
        CAPTURE(side.x);
        CAPTURE(side.y);
        {
            auto world = arena(AfterDeath::wait);
            world->get_player().health = 10;
            shoot_arrow_at_player(*world, side);
            world->update_arrows(1, false);
            const auto *end = world->round_over();
            REQUIRE(end != nullptr);
            CHECK(end->cause == DeathCause::arrow);
            CHECK(end->from.x == doctest::Approx(side.x));
            CHECK(end->from.y == doctest::Approx(side.y));
        }
        {
            auto world = arena(AfterDeath::wait);
            world->get_player().health = 20;
            bump_kamikaze(*world, 0, side);
            const auto *end = world->round_over();
            REQUIRE(end != nullptr);
            CHECK(end->cause == DeathCause::kamikaze);
            CHECK(end->from.x == doctest::Approx(side.x));
            CHECK(end->from.y == doctest::Approx(side.y));
            CHECK(world->reset_count() == 0);
            CHECK_FALSE(world->get_enemies()[0].is_active);
        }
    }
}

TEST_CASE("in the restart mode the round ends and the next starts at once") {
    auto world = arena(AfterDeath::restart);
    CHECK(world->after_death() == AfterDeath::restart);
    CHECK(dotio::Simulation{}.after_death() == AfterDeath::restart);
    world->get_player().health = 20;
    bump_kamikaze(*world, 0, {0, 1});
    CHECK(world->round_over() == nullptr);
    CHECK(world->reset_count() == 1);
    CHECK(world->get_player().health == world->get_player().max_health);
    REQUIRE(world->last_round().has_value());
    CHECK(world->last_round()->cause == DeathCause::kamikaze);
    CHECK(world->last_round()->from.y == doctest::Approx(1));
}

TEST_CASE("the round's numbers count every kill, the fastest bolt and its time") {
    auto world = arena(AfterDeath::wait);
    auto &player = world->get_player();
    const auto center = player.body.position;
    survive(*world, 7.25f);
    for (int kill = 0; kill < 105; ++kill) {
        auto &enemy = wake(*world, 0, center + kinetra::Vec2{300, 0});
        enemy.hits_remaining = 1;
        world->add_bolt(center + kinetra::Vec2{250, 0}, {10, 0});
        // The bolt runs its five updates to the enemy.
        for (int update = 0; update < 6 && enemy.is_active; ++update)
            world->update_bolts(1);
        REQUIRE_FALSE(enemy.is_active);
    }
    CHECK(player.kills == int(player.max_bullet_kills) + 1);
    // The player's own shot at the capped kills: 6 + 10 * 101 / 100 legacy pixels per update.
    player.mana = player.max_mana;
    player.cooldown = 0;
    player.shoot(center + kinetra::Vec2{0, -300}, false);
    player.health = 10;
    shoot_arrow_at_player(*world, {-1, 0});
    world->update_arrows(1, false);
    const auto *end = world->round_over();
    REQUIRE(end != nullptr);
    CHECK(end->numbers.difficulty == dotio::Difficulty::easy);
    CHECK(end->numbers.kills == 105);
    CHECK(end->numbers.highest_bolt_speed == doctest::Approx(16.1));
    CHECK(end->numbers.seconds_survived == doctest::Approx(world->survival_seconds()));
    CHECK(end->numbers.seconds_survived == doctest::Approx(7.25));
}

TEST_CASE("the health trace holds the last five seconds, ten samples a second, ending at the death") {
    auto world = arena(AfterDeath::wait);
    auto &player = world->get_player();
    // Six seconds of ticks, the player standing while its health falls by a quarter a tick.
    dotio::GameTick tick;
    const dotio::TickInput input;
    kinetra::Vec2 aim{};
    for (int update = 0; update < 360; ++update) {
        player.health = 100 - float(update) * 0.25f;
        dotio::TickContext context{*world, input, aim};
        tick.run(context);
    }
    player.health = 5;
    shoot_arrow_at_player(*world, {1, 0});
    world->update_arrows(1, false);
    const auto *end = world->round_over();
    REQUIRE(end != nullptr);
    const auto &trace = end->health_trace;
    CHECK(trace.size() == 50);
    CHECK(trace.back() == 0);
    // Sample k of the round is taken in update 6k - 1 (counting from 0), after regeneration.
    for (std::size_t i = 0; i + 1 < trace.size(); ++i) {
        CAPTURE(i);
        const int update = 6 * int(60 - 49 + i + 1) - 1;
        CHECK(trace[i] == doctest::Approx((100 - float(update) * 0.25f + 0.01f) / 100).epsilon(1e-4));
    }

    // A round shorter than five seconds starts at full health before its first sample.
    world->continue_round();
    run_ticks(*world, input, 60);
    world->get_player().health = 5;
    shoot_arrow_at_player(*world, {1, 0});
    world->update_arrows(1, false);
    REQUIRE(world->round_over() != nullptr);
    const auto &short_trace = world->round_over()->health_trace;
    for (std::size_t i = 0; i < 39; ++i)
        CHECK(short_trace[i] == 1);
    CHECK(short_trace.back() == 0);
}

TEST_CASE("a round with INVULNERABLE or a changed balance does not count") {
    const auto die = [](Simulation &world) {
        world.get_player().health = 10;
        shoot_arrow_at_player(world, {1, 0});
        world.update_arrows(1, false);
        REQUIRE(world.round_over() != nullptr);
        return *world.round_over();
    };
    auto world = arena(AfterDeath::wait);
    run_ticks(*world, {}, 30);
    const auto clean = die(*world);
    CHECK(clean.counts());
    CHECK_FALSE(clean.invulnerable_used);
    CHECK_FALSE(clean.balance_changed);

    // INVULNERABLE in one tick of the round, off again before the death.
    world->continue_round();
    run_ticks(*world, {.invulnerable = true}, 1);
    run_ticks(*world, {}, 30);
    const auto invulnerable = die(*world);
    CHECK(invulnerable.invulnerable_used);
    CHECK_FALSE(invulnerable.counts());

    // The next round counts again.
    world->continue_round();
    CHECK(die(*world).counts());

    // A balance changed for one tick and restored, then the enemy tuning changed at the death.
    world->continue_round();
    world->settings().spawn_rate_multiplier *= 2;
    run_ticks(*world, {}, 1);
    world->reset_tuning();
    run_ticks(*world, {}, 30);
    const auto tuned = die(*world);
    CHECK(tuned.balance_changed);
    CHECK_FALSE(tuned.invulnerable_used);
    CHECK_FALSE(tuned.counts());

    world->continue_round();
    world->enemy_tuning().wander = dotio::WanderMode::path;
    CHECK_FALSE(die(*world).counts());
}
