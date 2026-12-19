#include "demo/application.h"
#include "demo/testing/scenes.h"

#include <kinetra/simulation/physics.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace {
using demo::testing::max_penetration;
using demo::testing::tick;
using demo::testing::wall;
using kinetra::Body;
using kinetra::Vec2;

constexpr float arrival = 0.6f;

struct Trip {
    Vec2 from, to;
};

struct Run : kinetra_lab::testing::PassingTally {
    std::size_t contact_ticks{};
    std::vector<bool> arrived;
    bool all_arrived() const {
        return std::ranges::all_of(arrived, [](bool a) { return a; });
    }
};

std::vector<Vec2> starts(const std::vector<Trip> &trips) {
    std::vector<Vec2> result;
    for (const auto &trip : trips)
        result.push_back(trip.from);
    return result;
}

struct Arena {
    std::vector<Trip> trips;
    demo::Simulation scene;

    Arena(std::vector<Trip> agent_trips, bool reciprocal, std::vector<Body> inner = {})
        : trips(std::move(agent_trips)), scene(demo::testing::arena(starts(trips), std::move(inner), 0.4f)) {
        scene.set_reciprocal_avoidance(reciprocal);
        scene.set_passing(true);
        for (std::size_t i = 0; i < trips.size(); ++i)
            scene.command_agent(i, trips[i].to);
    }

    template <typename Each> Run run(int ticks, Each each) {
        Run result;
        result.arrived.assign(trips.size(), false);
        for (int t = 0; t < ticks; ++t) {
            scene.update(tick, {});
            for (const auto &event : scene.passing().events())
                result.count(event);
            result.contact_ticks += demo::testing::deepest_overlap(scene) > max_penetration;
            for (std::size_t i = 0; i < trips.size(); ++i)
                if (kinetra::distance(demo::testing::position(scene, i), trips[i].to) < arrival)
                    result.arrived[i] = true;
            each(scene, result);
        }
        return result;
    }
    Run run(int ticks) {
        return run(ticks, [](const demo::Simulation &, const Run &) {});
    }

    void form() {
        for (int t = 0; t < 1200 && scene.passing().plans().empty(); ++t)
            scene.update(tick, {});
        REQUIRE_FALSE(scene.passing().plans().empty());
    }
};

void report(const Run &run) {
    MESSAGE("formed=" << run.formed << " crossings=" << run.crossings << " completed=" << run.completed
                      << " obstructed=" << run.obstructed << " other=" << run.other_ends
                      << " contact_ticks=" << run.contact_ticks);
}
}

TEST_CASE("two agents head-on in the open pass in agreed lanes and both arrive without contact") {
    for (const bool reciprocal : {true, false}) {
        CAPTURE(reciprocal);
        Arena arena({{{-12, 0}, {12, 0}}, {{12, 0}, {-12, 0}}}, reciprocal);
        const auto run = arena.run(1800);
        report(run);
        CHECK(run.formed == 1);
        CHECK(run.completed == 1);
        CHECK(run.all_arrived());
        CHECK(run.contact_ticks == 0);
    }
}

TEST_CASE("one agent against two in a column plans to pass and every agent arrives without contact") {
    for (const bool reciprocal : {true, false}) {
        CAPTURE(reciprocal);
        Arena arena({{{-14, 0}, {14, 0}}, {{12, 0}, {-12, 0}}, {{15, 0}, {-15, 0}}}, reciprocal);
        const auto run = arena.run(2400);
        report(run);
        CHECK(run.formed >= 1);
        CHECK(run.all_arrived());
        CHECK(run.contact_ticks == 0);
    }
}

TEST_CASE("a body that stops on a lane ends the plan as obstructed and both agents still arrive") {
    for (const bool reciprocal : {true, false}) {
        CAPTURE(reciprocal);
        Arena arena({{{-12, 0}, {12, 0}}, {{12, 0}, {-12, 0}}}, reciprocal);
        bool placed = false;
        const auto run = arena.run(2400, [&](demo::Simulation &scene, const Run &) {
            const auto plans = scene.passing().plans();
            if (placed || plans.empty())
                return;
            auto &player = scene.moving_body(scene.bodies().player());
            player.position = plans.front().lanes[0].exit;
            player.velocity = {};
            placed = true;
        });
        report(run);
        CHECK(placed);
        CHECK(run.obstructed >= 1);
        CHECK(run.all_arrived());
        CHECK(run.contact_ticks == 0);
    }
}

TEST_CASE("two streams through a doorway plan to pass and every agent arrives without contact") {
    for (const bool reciprocal : {true, false}) {
        CAPTURE(reciprocal);
        std::vector<Trip> trips;
        for (const float side : {-1.f, 1.f})
            for (int row = 0; row < 3; ++row) {
                const Vec2 home{side * (9.f + 2.f * float(row)), 1.8f * float(row - 1)};
                trips.push_back({home, {-home.x, home.y}});
            }
        Arena arena(trips, reciprocal, {wall({0, -8.5f}, {0.7f, 5.5f}), wall({0, 8.5f}, {0.7f, 5.5f})});
        const auto run = arena.run(3600);
        report(run);
        CHECK(run.formed >= 1);
        CHECK(run.all_arrived());
        CHECK(run.contact_ticks == 0);
    }
}

TEST_CASE("PASSING runs at the debug menu's extreme tuning") {
    for (const float horizon : {0.25f, 1.5f, 4.f}) {
        CAPTURE(horizon);
        Arena arena({{{-12, 0}, {12, 0}}, {{12, 0}, {-12, 0}}}, true);
        auto &motion = arena.scene.tuning().motion;
        motion.max_speed = 16;
        motion.max_acceleration = 1;
        motion.horizon = horizon;
        CHECK_NOTHROW(arena.run(600));
    }
}

TEST_CASE("a new goal, PASSING off and renumbered bodies end the plans") {
    {
        Arena arena({{{-12, 0}, {12, 0}}, {{12, 0}, {-12, 0}}}, true);
        arena.form();
        arena.trips[0].to = {-12, 8};
        arena.scene.command_agent(0, arena.trips[0].to);
        CHECK(arena.scene.passing().plans().empty());
        const auto run = arena.run(2400);
        CHECK(run.all_arrived());
        CHECK(run.contact_ticks == 0);
    }
    {
        Arena arena({{{-12, 0}, {12, 0}}, {{12, 0}, {-12, 0}}}, true);
        arena.form();
        arena.scene.set_passing(false);
        CHECK(arena.scene.passing().plans().empty());
        CHECK_FALSE(arena.scene.passing().on());
        const auto run = arena.run(2400);
        CHECK(run.formed == 0);
        CHECK(run.all_arrived());
    }
    {
        Arena arena({{{-12, 0}, {12, 0}}, {{12, 0}, {-12, 0}}}, true);
        arena.form();
        const std::vector bodies{arena.scene.bodies().movers()[2], arena.scene.bodies().movers()[1]};
        arena.scene.place_agents(bodies, 7);
        CHECK(arena.scene.passing().plans().empty());
    }
}
