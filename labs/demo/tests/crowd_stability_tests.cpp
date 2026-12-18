#include "demo/testing/scenes.h"
#include "kinetra_lab/debug.h"

#include <doctest/doctest.h>

#include <algorithm>

namespace {
constexpr int ticks_per_second = static_cast<int>(demo::real_time_ups);
constexpr int dense_crowd_ticks = 60 * ticks_per_second;

void soak(unsigned seed, demo::WanderMode wander) {
    demo::Application application(240, seed);
    application.tuning().wander.mode = wander;
    auto camera = demo::testing::session_camera();
    for (int tick = 0; tick < dense_crowd_ticks; ++tick) {
        INFO("tick " << tick);
        application.advance(demo::tick_seconds, {}, camera);
        const auto &world = application.simulation().bodies().world();
        REQUIRE_MESSAGE(!world.sweep_budget_exhausted(),
                        "Ordinary crowd contact exhausted the swept-event budget");
        const auto bodies = world.bodies();
        const bool finite = std::all_of(bodies.begin(), bodies.end(), [](const kinetra::Body &body) {
            return kinetra::finite(body.position) && kinetra::finite(body.velocity);
        });
        REQUIRE_MESSAGE(finite, "Crowd motion produced nonfinite state");
    }
}

void check_agents_stay_around_a_standing_player(demo::WanderMode wander) {
    demo::Application application(48, 42);
    application.tuning().wander.mode = wander;
    auto camera = demo::testing::session_camera();
    const auto active = [&] {
        const auto agents = application.simulation().population().agents();
        return std::count_if(agents.begin(), agents.end(), [](const auto &agent) { return agent.active(); });
    };
    demo::FrameCommands commands;
    commands.ups = kinetra_lab::fastest_ups;
    const double elapsed_per_tick = 1.0 / static_cast<double>(commands.ups);
    int tick = 0;
    const auto advance_to = [&](int checkpoint) {
        for (; tick < checkpoint; ++tick) {
            application.advance(elapsed_per_tick, commands, camera);
            REQUIRE(application.ticks_run() == 1);
        }
    };
    advance_to(ticks_per_second);
    const auto early = active();
    REQUIRE(early > 0);
    for (const int checkpoint : {dense_crowd_ticks, kinetra_lab::testing::long_run_ticks}) {
        advance_to(checkpoint);
        const auto retained = active();
        INFO("tick " << tick << ", initial active agents: " << early << ", now: " << retained);
        CHECK(retained * 5 >= early * 4);
    }
}
}

TEST_CASE("a dense crowd with seed 123 keeps finite motion and its sweep budget for 60 seconds") {
    soak(123, demo::WanderMode::steering);
}

TEST_CASE("a dense crowd with seed 456 keeps finite motion and its sweep budget for 60 seconds") {
    soak(456, demo::WanderMode::steering);
}

TEST_CASE("a dense crowd of route wanderers keeps finite motion and its sweep budget for 60 seconds") {
    soak(123, demo::WanderMode::route);
}

TEST_CASE("agents stay around a standing player when they wander by steering") {
    check_agents_stay_around_a_standing_player(demo::WanderMode::steering);
}

TEST_CASE("agents stay around a standing player when they wander by route") {
    check_agents_stay_around_a_standing_player(demo::WanderMode::route);
}
