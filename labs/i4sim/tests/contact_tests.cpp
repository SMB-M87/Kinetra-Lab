#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/showcase.h"
#include "kinetra_lab/testing/test_support.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

using namespace i4sim;

namespace {
using kinetra_lab::testing::long_run_ticks;

MotionSettings fullest_motion() {
    MotionSettings motion;
    motion.profile = SteeringProfile::reciprocal;
    motion.path_planning = true;
    motion.heatmap = false;
    motion.route_recovery = motion.parking_traffic = motion.junction_traffic = motion.corridor_traffic = true;
    motion.predictive_passing = motion.make_way = motion.departure_check = motion.right_of_way = true;
    return motion;
}

std::filesystem::path blueprint_path(const std::string &name) {
    if (name == "test-environment")
        return test::fixture_blueprint(name);
    return default_blueprint_directory() / (name + ".json");
}

struct Outcome {
    std::uint64_t ticks{}, completed{}, collisions{}, contact_ticks{}, safety_stops{};
    std::uint64_t longest_stranded{};
    std::uint64_t longest_yielding{};
};

Outcome run(const std::string &name, std::uint32_t seed, MotionSettings motion,
            std::uint64_t ticks = std::uint64_t(long_run_ticks)) {
    Simulation simulation(load_blueprint(blueprint_path(name)), seed);
    simulation.configure_motion(motion);
    simulation.record_events(true);
    simulation.run();
    const auto count = simulation.fleet().movers.size();
    std::vector<std::optional<std::uint64_t>> ended(count), standing(count);
    Outcome outcome;
    std::size_t seen = 0;
    while (simulation.running() && simulation.ticks() < ticks) {
        simulation.tick();
        const auto events = simulation.event_log().events();
        for (; seen < events.size(); ++seen)
            if (events[seen].kind == EventKind::make_way_ended)
                ended[events[seen].movers[1]] = standing[events[seen].movers[1]] = events[seen].tick;
        for (std::size_t i = 0; i < count; ++i) {
            const auto &m = simulation.fleet().movers[i];
            if (m.goal_source != GoalKind::making_way) {
                ended[i].reset();
                standing[i].reset();
                continue;
            }
            if (!ended[i])
                continue;
            outcome.longest_yielding = std::max(outcome.longest_yielding, simulation.ticks() - *ended[i]);
            if (m.moving() || m.operator_held)
                standing[i] = simulation.ticks();
            else
                outcome.longest_stranded =
                    std::max(outcome.longest_stranded, simulation.ticks() - *standing[i]);
        }
    }
    outcome.ticks = simulation.ticks();
    outcome.completed = simulation.production().completed();
    outcome.collisions = simulation.motion().collisions();
    outcome.contact_ticks = simulation.motion().contact_ticks();
    outcome.safety_stops = simulation.motion().safety_stops();
    return outcome;
}

constexpr std::uint64_t longest_yielding_ticks = 2000;

void check(const Outcome &outcome, std::uint64_t least_completed, std::uint64_t ticks_per_stop) {
    CAPTURE(outcome.completed);
    CAPTURE(outcome.safety_stops);
    CAPTURE(outcome.longest_stranded);
    CAPTURE(outcome.longest_yielding);
    CHECK(outcome.ticks == std::uint64_t(long_run_ticks));
    CHECK(outcome.collisions == 0);
    CHECK(outcome.contact_ticks == 0);
    CHECK(outcome.completed >= least_completed);
    CHECK(outcome.safety_stops * ticks_per_stop <= outcome.ticks);
    CHECK(outcome.longest_stranded <= 241);
    CHECK(outcome.longest_yielding <= longest_yielding_ticks);
}
}

TEST_CASE("test-environment never touches under the fullest motion configuration") {
    for (const std::uint32_t seed : {42u, 915839214u}) {
        CAPTURE(seed);
        check(run("test-environment", seed, fullest_motion()), 20, 1000);
    }
}

TEST_CASE("test-environment's head-on standstill no longer stops production") {
    check(run("test-environment", 5, fullest_motion()), 28, 1000);
}

TEST_CASE("test-environment's MAKE WAY standstill no longer stops production") {
    auto motion = fullest_motion();
    motion.steps_per_second = 400;
    constexpr std::uint64_t ticks = 200'000;
    const auto outcome = run("test-environment", 92, motion, ticks);
    CAPTURE(outcome.longest_yielding);
    CHECK(outcome.ticks == ticks);
    CHECK(outcome.collisions == 0);
    CHECK(outcome.contact_ticks == 0);
    CHECK(outcome.completed >= 32);
    CHECK(outcome.longest_yielding <= 2 * longest_yielding_ticks);
}

TEST_CASE("1680x960+ never touches under the fullest motion configuration") {
    for (const std::uint32_t seed : {42u, 915839214u}) {
        CAPTURE(seed);
        check(run("1680x960+", seed, fullest_motion()), 25, 1000);
    }
}

TEST_CASE("3840x2400 never touches under the fullest motion configuration") {
    for (const std::uint32_t seed : {42u, 915839214u}) {
        CAPTURE(seed);
        check(run("3840x2400", seed, fullest_motion()), 90, 400);
    }
}

TEST_CASE("4320x2400 never touches under the fullest motion configuration") {
    for (const std::uint32_t seed : {42u, 915839214u}) {
        CAPTURE(seed);
        check(run("4320x2400", seed, fullest_motion()), 70, 100);
    }
}

TEST_CASE("8640x4800 never touches under the fullest motion configuration") {
    check(run("8640x4800", 42, fullest_motion()), 50, 50);
}

TEST_CASE("every steering profile with its defaults never touches") {
    for (const auto profile : {SteeringProfile::improved, SteeringProfile::original,
                               SteeringProfile::experimental_rvo, SteeringProfile::reciprocal})
        for (const std::string name : {"test-environment", "1680x960+"}) {
            const std::string profile_label = profile_name(profile);
            CAPTURE(profile_label);
            CAPTURE(name);
            MotionSettings motion;
            motion.profile = profile;
            const auto outcome = run(name, 7, motion);
            CAPTURE(outcome.safety_stops);
            CHECK(outcome.ticks == std::uint64_t(long_run_ticks));
            CHECK(outcome.collisions == 0);
            CHECK(outcome.contact_ticks == 0);
            CHECK(outcome.completed > 0);
        }
}

TEST_CASE("test-environment keeps producing past the ticks at which its parking block locked") {
    for (const std::uint32_t seed : {42u, 915839214u}) {
        CAPTURE(seed);
        Simulation simulation(load_blueprint(blueprint_path("test-environment")), seed);
        simulation.run();
        constexpr std::uint64_t checkpoint = 200'000, end = 250'000;
        while (simulation.ticks() < checkpoint)
            simulation.tick();
        const auto at_checkpoint = simulation.production().completed();
        while (simulation.ticks() < end)
            simulation.tick();
        CHECK(at_checkpoint >= 60);
        CHECK(simulation.production().completed() >= at_checkpoint + 10);
        CHECK(simulation.motion().collisions() == 0);
    }
}
