#include "dotio/frame/tick.h"
#include "dotio/round.h"
#include "dotio/simulation.h"
#include "dotio/testing/worlds.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <memory>

using namespace dotio::testing;

namespace {
using dotio::AfterDeath;
using dotio::DeathCause;
using dotio::Simulation;

std::unique_ptr<Simulation> arena(AfterDeath mode) {
    auto world = std::make_unique<Simulation>(dotio::Difficulty::easy);
    open_map(world->grid());
    const auto center = cell_center(77, 77);
    world->set_player(dotio::Player(world.get(), center, 0));
    world->set_ghost(dotio::Player(world.get(), center, 0));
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

void run_ticks(Simulation &world, const dotio::TickInput &input, int ticks) {
    dotio::GameTick tick;
    kinetra::Vec2 aim = world.get_player().body.position + kinetra::Vec2{0, -300};
    for (int i = 0; i < ticks; ++i) {
        dotio::TickContext context{world, input, aim};
        tick.run(context);
    }
}

void kill_with_bolt(Simulation &world, float speed) {
    const auto center = world.get_player().body.position;
    auto &enemy = wake(world, 0, center + kinetra::Vec2{300, 0});
    enemy.hits_remaining = 1;
    world.add_bolt(center + kinetra::Vec2{250, 0}, {speed, 0});
    for (int update = 0; update < 100 && enemy.is_active; ++update)
        world.update_bolts(1);
    REQUIRE_FALSE(enemy.is_active);
}

dotio::RoundEnd die_to_arrow(Simulation &world) {
    world.get_player().health = 10;
    const auto player = world.get_player().body.position;
    world.add_arrow(player + kinetra::Vec2{100, 0}, {-200, 0});
    world.update_arrows(1, false);
    REQUIRE(world.last_round().has_value());
    return *world.last_round();
}

void next_round(Simulation &world) {
    if (world.after_death() == AfterDeath::wait) {
        REQUIRE(world.round_over() != nullptr);
        world.continue_round();
    }
    REQUIRE(world.round_over() == nullptr);
}
}

TEST_CASE("each round counts its own kills, fastest bolt and INVULNERABLE, in both modes") {
    for (const auto mode : {AfterDeath::restart, AfterDeath::wait}) {
        CAPTURE(int(mode));
        auto world = arena(mode);
        run_ticks(*world, {.invulnerable = true}, 1);
        kill_with_bolt(*world, 30);
        kill_with_bolt(*world, 50);
        kill_with_bolt(*world, 20);
        const auto first = die_to_arrow(*world);
        CHECK(first.numbers.kills == 3);
        CHECK(first.numbers.highest_bolt_speed == doctest::Approx(50));
        CHECK(first.invulnerable_used);

        next_round(*world);
        CHECK(world->reset_count() == 1);
        run_ticks(*world, {}, 1);
        kill_with_bolt(*world, 12);
        const auto second = die_to_arrow(*world);
        CHECK(second.numbers.kills == 1);
        CHECK(second.numbers.highest_bolt_speed == doctest::Approx(12));
        CHECK_FALSE(second.invulnerable_used);
        CHECK(second.counts());

        next_round(*world);
        const auto third = die_to_arrow(*world);
        CHECK(third.numbers.kills == 0);
        CHECK(third.numbers.highest_bolt_speed == 0);
    }
}

TEST_CASE("the dying ticks change neither the round's end nor the next round") {
    auto world = arena(AfterDeath::wait);
    auto &player = world->get_player();
    run_ticks(*world, {}, 60);
    kill_with_bolt(*world, 40);
    player.mana = 50;
    const auto end = die_to_arrow(*world);
    REQUIRE(world->round_over() != nullptr);
    REQUIRE(end.counts());

    run_ticks(*world, {.shoot = true, .invulnerable = true}, 30);
    world->settings().spawn_rate_multiplier *= 2;
    run_ticks(*world, {}, 1);
    world->reset_tuning();
    kill_with_bolt(*world, 90);
    run_ticks(*world, {}, 30);

    const auto *over = world->round_over();
    REQUIRE(over != nullptr);
    CHECK(over->numbers.kills == end.numbers.kills);
    CHECK(over->numbers.highest_bolt_speed == doctest::Approx(end.numbers.highest_bolt_speed));
    CHECK(over->numbers.seconds_survived == doctest::Approx(end.numbers.seconds_survived));
    CHECK(over->health_trace == end.health_trace);
    CHECK(over->counts());
    CHECK(player.mana == doctest::Approx(50));

    world->continue_round();
    const auto next = die_to_arrow(*world);
    CHECK(next.numbers.kills == 0);
    CHECK(next.numbers.highest_bolt_speed == 0);
    CHECK_FALSE(next.invulnerable_used);
    CHECK_FALSE(next.balance_changed);
    CHECK(next.counts());
    for (std::size_t i = 0; i + 1 < next.health_trace.size(); ++i)
        CHECK(next.health_trace[i] == 1);
}

TEST_CASE("in the restart mode the round's end holds its time and the new round's clock starts at zero") {
    auto world = arena(AfterDeath::restart);
    world->stream_enemies(world->get_player().body.position, {100, 100}, {200, 200}, {300, 300}, 4.5f);
    open_map(world->grid());
    const auto end = die_to_arrow(*world);
    CHECK(end.numbers.seconds_survived == doctest::Approx(4.5));
    CHECK(end.numbers.difficulty == dotio::Difficulty::easy);
    CHECK(end.cause == DeathCause::arrow);
    CHECK(end.health_trace.back() == 0);
    CHECK(world->round_over() == nullptr);
    CHECK(world->reset_count() == 1);
    CHECK(world->survival_seconds() == 0);
    CHECK(world->get_player().health == world->get_player().max_health);
}

TEST_CASE("end_round normalizes the direction, keeps zero for none and ignores a second death") {
    auto world = arena(AfterDeath::wait);
    world->end_round(DeathCause::kamikaze, {-3, 4});
    const auto *end = world->round_over();
    REQUIRE(end != nullptr);
    CHECK(end->cause == DeathCause::kamikaze);
    CHECK(end->from.x == doctest::Approx(-0.6));
    CHECK(end->from.y == doctest::Approx(0.8));

    world->end_round(DeathCause::arrow, {1, 0});
    REQUIRE(world->round_over() == end);
    CHECK(end->cause == DeathCause::kamikaze);
    CHECK(end->from.x == doctest::Approx(-0.6));
    CHECK(world->reset_count() == 0);

    world->continue_round();
    world->end_round(DeathCause::arrow, {});
    REQUIRE(world->round_over() != nullptr);
    CHECK(world->round_over()->from.x == 0);
    CHECK(world->round_over()->from.y == 0);
}

TEST_CASE("the last round outlives the next round's start, and initialize forgets it but keeps the mode") {
    auto world = arena(AfterDeath::wait);
    CHECK_FALSE(world->last_round().has_value());
    world->end_round(DeathCause::kamikaze, {0, 1});
    world->continue_round();
    CHECK(world->round_over() == nullptr);
    REQUIRE(world->last_round().has_value());
    CHECK(world->last_round()->cause == DeathCause::kamikaze);

    world->end_round(DeathCause::arrow, {1, 0});
    REQUIRE(world->round_over() != nullptr);
    world->initialize(7, dotio::Difficulty::easy);
    CHECK(world->after_death() == AfterDeath::wait);
    CHECK(world->round_over() == nullptr);
    CHECK_FALSE(world->last_round().has_value());

    world->reset();
    CHECK(world->after_death() == AfterDeath::wait);
}
