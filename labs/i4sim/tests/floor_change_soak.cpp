#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/floor_changes.h"
#include "i4sim/testing/floors.h"
#include "i4sim/testing/invariants.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <variant>
#include <vector>

using namespace i4sim;

TEST_CASE("hundreds of seeds of random edits at random ticks keep every rule") {
    std::size_t runs = 0, changes = 0;
    std::size_t moved = 0, removed = 0, smaller = 0, with_failed = 0, with_closed = 0;
    std::uint64_t steps = 0;
    for (const auto &floor : test::shipped_floors()) {
        const auto name = floor.stem().string();
        CAPTURE(name);
        const bool largest = name == "8640x4800", large = name == "3840x2400" || name == "4320x2400";
        const std::uint32_t seeds = largest ? 4 : 30;
        const std::uint64_t ticks = largest ? 1000 : large ? 3000 : 12000;
        for (std::uint32_t seed = 101; seed < 101 + seeds; ++seed) {
            CAPTURE(seed);
            const auto outcome =
                test::run_random_edits({.floor = floor,
                                        .seed = seed,
                                        .motion = seed % 2 ? MotionSettings{} : test::every_switch(),
                                        .ticks = ticks,
                                        .longest_pause = seed % 3 == 0 ? 2400u : 600u,
                                        .disturb = true});
            ++runs;
            changes += outcome.changes;
            steps += outcome.steps;
            moved += outcome.moved;
            removed += outcome.removed;
            smaller += outcome.smaller;
            with_failed += outcome.with_failed;
            with_closed += outcome.with_closed;
            CHECK_MESSAGE(outcome.faults.empty(), (outcome.faults.empty() ? "" : outcome.faults.front()));
        }
    }
    CHECK(runs >= 300);
    CHECK(changes >= 2000);
    CHECK(steps >= 500);
    for (const auto count : {moved, removed, smaller, with_failed, with_closed})
        CHECK(count >= 200);
}

TEST_CASE("every order open when movers and a station go completes, with a failed mover beside them") {
    constexpr std::uint64_t minute = 12000;
    std::size_t without_mover = 0, stations_gone = 0;
    for (const auto &file : test::shipped_floors()) {
        const auto name = file.stem().string();
        if (name == "8640x4800")
            continue;
        CAPTURE(name);
        for (std::uint32_t seed = 1; seed <= 8; ++seed) {
            CAPTURE(seed);
            std::mt19937 random(seed);
            auto whole = load_blueprint(file);
            whole.time_cap = 18000;
            Simulation run(whole, seed);
            run.configure_motion(seed % 2 ? MotionSettings{} : test::every_switch());
            run.run();
            const auto change_at = 1000 + random() % 9000;
            while (run.ticks() < change_at)
                run.tick();
            auto floor = test::draft_of(run);
            if (floor.movers.size() < 3 || floor.producers.empty())
                continue;
            const auto failed = random() % 3 == 0;
            if (failed)
                REQUIRE(run.disrupt({DisruptionKind::mover_failure, 0, true}));
            const auto go = 1 + random() % (floor.movers.size() - 2);
            for (std::size_t i = 0; i < go; ++i)
                floor = std::get<Edit>(
                            delete_piece(floor, {PieceKind::mover, 1 + random() % (floor.movers.size() - 1)}))
                            .floor;
            const auto station = random() % floor.producers.size();
            if (std::ranges::count(floor.producers, floor.producers[station].model,
                                   &ProducerDefinition::model) > 1) {
                floor = std::get<Edit>(delete_piece(floor, {PieceKind::station, station})).floor;
                ++stations_gone;
            }
            auto changed = changed_floor(run, floor);
            std::vector<std::uint64_t> left;
            for (const auto &order : changed.production().products()) {
                left.push_back(order.id);
                without_mover += !order.mover;
            }
            const auto end = changed.ticks() + 60 * minute, healed = changed.ticks() + 2 * minute;
            test::InvariantChecker checker(changed.motion_settings(), floor.dimension);
            while (!left.empty() && changed.ticks() < end && changed.state() == RunState::running) {
                if (failed && changed.ticks() == healed)
                    REQUIRE(changed.disrupt({DisruptionKind::mover_failure, 0, false}));
                const auto done = changed.production().completed();
                changed.tick();
                checker.observe(changed);
                if (changed.production().completed() > done)
                    std::erase_if(left, [&changed](std::uint64_t id) {
                        const auto &orders = changed.production().completed_products();
                        return std::ranges::find(orders, id, &Product::id) != orders.end();
                    });
            }
            CHECK_MESSAGE(checker.violations() == 0, checker.first_violation());
            CHECK_MESSAGE(left.empty(), left.size() << " orders left");
        }
    }
    CHECK(without_mover >= 100);
    CHECK(stations_gone >= 10);
}
