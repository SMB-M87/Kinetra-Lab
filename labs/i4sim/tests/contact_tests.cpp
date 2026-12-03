// Long headless runs that check i4sim movers never touch: every bundled factory under the
// fullest motion configuration (Reciprocal, plain A*, recovery and every traffic policy), and
// every steering profile with its defaults. Each run lasts `long_run_ticks`, long enough for
// the rare situations that short runs miss: on 2026-11-28 a sweep of 300,000 ticks per run
// found contacts on 4320x2400 in nine of ten seeds and on test-environment in three, all
// gone with SAFETY STOP. A run also checks that production goes on, that SAFETY STOP stays
// an exception rather than the way movers stop, and that no mover stays stranded after
// MAKE WAY. One case runs at 400 steps per second, where a yielding mover locked on its way
// home.
//
// Labelled soak: together they take about a minute in a Release build.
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

/// Reciprocal steering on plain A* routes, with recovery and every traffic policy: the
/// configuration with the most coordination at once.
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

/// What a run shows; the checks read it after the run.
struct Outcome {
    std::uint64_t ticks{}, completed{}, collisions{}, contact_ticks{}, safety_stops{};
    /// Longest a mover stood still on its own under MAKE WAY after its trip ended, in ticks.
    std::uint64_t longest_stranded{};
    /// Longest a mover stayed under MAKE WAY after its trip ended, driving or standing, in ticks.
    std::uint64_t longest_yielding{};
};

Outcome run(const std::string &name, std::uint32_t seed, MotionSettings motion,
            std::uint64_t ticks = std::uint64_t(long_run_ticks)) {
    Simulation simulation(load_blueprint(blueprint_path(name)), seed);
    simulation.configure_motion(motion);
    simulation.record_events(true);
    simulation.run();
    const auto count = simulation.fleet().movers.size();
    // Per mover under MAKE WAY whose trip ended: the tick it ended, and the tick since which
    // the mover stands still on its own.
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

/// The longest a mover may stay under MAKE WAY after its trip ended, in ticks at the default
/// step: 10 seconds, several times the drive home from a refuge, which lies within two cells.
constexpr std::uint64_t longest_yielding_ticks = 2000;

/// Checks one run of `long_run_ticks` at the default step: the whole run without a contact,
/// products completing, SAFETY STOP used less than once per `ticks_per_stop` ticks, no mover left
/// standing under MAKE WAY much longer than the 240 ticks after which it is given back, and none
/// left under it for more than `longest_yielding_ticks` after its trip ended.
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
} // namespace

// The least completed products lie well below what the 2026-11-28 sweep measured over the
// first 100,000 ticks, and the SAFETY STOP ceilings well above the most it measured, so the
// checks catch a collapse rather than noise.

TEST_CASE("test-environment never touches under the fullest motion configuration") {
    for (const std::uint32_t seed : {42u, 915839214u}) {
        CAPTURE(seed);
        check(run("test-environment", seed, fullest_motion()), 20, 1000);
    }
}

TEST_CASE("test-environment's head-on standstill no longer stops production") {
    // Seed 5 locked head-on after 18 products by tick 100,000 before RIGHT OF WAY granted one
    // of the pair the right of way and the other cleared its leg; on 2026-11-29 it completed
    // 35 by then.
    check(run("test-environment", 5, fullest_motion()), 28, 1000);
}

TEST_CASE("test-environment's MAKE WAY standstill no longer stops production") {
    // Seed 92 at 400 steps per second: mover 9 made way at 335 s, its trip ended, and on its way
    // home it locked nose to nose with a mover bound for the place behind it. It kept driving
    // and so stayed under MAKE WAY for good, with the product whose turn it was: the factory
    // stopped after 26 products, at 381 s. Since 2026-11-30 a yielding mover that gets no
    // nearer goes back to the factory, and the run completes 36 products in its first 500 s.
    auto motion = fullest_motion();
    motion.steps_per_second = 400;
    constexpr std::uint64_t ticks = 200'000;
    const auto outcome = run("test-environment", 92, motion, ticks);
    CAPTURE(outcome.longest_yielding);
    CHECK(outcome.ticks == ticks);
    CHECK(outcome.collisions == 0);
    CHECK(outcome.contact_ticks == 0);
    CHECK(outcome.completed >= 32);
    // As check() requires at the default step, at twice the steps per second.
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
    // Improved's defaults touched 16 times in 20,000 ticks on test-environment, seed 42,
    // before SAFETY STOP; RVO experiment 24 times in 10,000 on 1680x960+, seed 7.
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
    // With the default motion, both seeds stopped for good on 2026-11-27, after 44 products at
    // tick 128,008 and 39 at tick 109,454: the mover heading Kuka's queue stood at an enclosed
    // place of the parking block, shut in by the mover of the next product, which waited at its
    // own parking place below it. With that fixed, seed 915839214 stopped at tick 184,466 while
    // a queue head left its parking row on the plain grid route, into the corner of the
    // neighbor beside it, where SAFETY STOP held it. Products must keep completing after both.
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
