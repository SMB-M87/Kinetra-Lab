#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/mover_steering.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/shuttle.h"
#include "i4sim/simulation/detail/stall_detector.h"
#include "i4sim/simulation/detail/wait_graph.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/flow_metrics.h"
#include "i4sim/simulation/planning_metrics.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/event_counts.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/policy_work.h"
#include "i4sim/testing/resting.h"
#include "i4sim/testing/showcase.h"
#include "i4sim/testing/standing.h"
#include "i4sim/testing/two_cell_lane.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/box_route.h>
#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/graph.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/state_text.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

using namespace i4sim;
using test::stands_on;

namespace {
using Cycles = std::vector<std::vector<std::size_t>>;

MotionSettings reciprocal(bool guaranteed) {
    MotionSettings motion;
    motion.profile = SteeringProfile::reciprocal;
    motion.geometry.guaranteed_avoidance = guaranteed;
    return motion;
}

MotionSettings plain_reciprocal(bool guaranteed) {
    auto motion = test::with_plain_reciprocal();
    motion.geometry.guaranteed_avoidance = guaranteed;
    return motion;
}

Simulation corridor(const MotionSettings &motion, std::optional<float> parked = std::nullopt) {
    auto blueprint = load_blueprint(test::showcase_blueprint("corridor-passing"));
    if (parked)
        blueprint.movers[0].position.x = *parked;
    Simulation simulation(blueprint);
    simulation.set_workload(false);
    simulation.configure_motion(motion);
    if (!parked)
        REQUIRE(simulation.move_to(0, {1900, 700}));
    REQUIRE(simulation.move_to(1, {300, 700}));
    simulation.run();
    return simulation;
}

bool stands(const Simulation &simulation, std::size_t mover) {
    const auto step =
        detail::per_tick_settings(simulation.motion_settings(), simulation.blueprint().length_scale);
    return detail::stands_on_its_way(simulation.fleet().movers[mover], step);
}

struct Observed {
    FlowMetrics flow;
    PlanningMetrics planning;

    void tick(Simulation &simulation) {
        if (simulation.ticks() == 0)
            planning.start(simulation, flow.windows());
        simulation.tick();
        flow.observe(simulation);
        planning.observe(simulation, flow.windows());
    }
};
}

TEST_CASE("a head-on pair in a corridor is a cycle in the tick both stand, until one of them moves on") {
    for (const bool guaranteed : {false, true}) {
        CAPTURE(guaranteed);
        auto simulation = corridor(reciprocal(guaranteed));
        Observed observed;
        observed.tick(simulation);
        while (!(stands(simulation, 0) && stands(simulation, 1))) {
            CHECK(simulation.wait_graph().cycles().empty());
            CHECK(observed.planning.cycles().found == 0);
            REQUIRE(simulation.ticks() < 2000);
            observed.tick(simulation);
        }
        const double closed = simulation.time();
        CHECK(simulation.wait_graph().cycles() == Cycles{{0, 1}});
        CHECK(observed.planning.cycles().found == 1);
        CHECK(observed.planning.cycles().longest_seconds == 0);
        if (!guaranteed)
            continue;
        for (int tick = 0; tick < 2400; ++tick)
            observed.tick(simulation);
        auto cycles = observed.planning.cycles();
        CHECK(cycles.found == 1);
        CHECK(cycles.late == 1);
        CHECK(cycles.longest_seconds == doctest::Approx(simulation.time() - closed));
        CHECK(observed.planning.seals().found == 0);
        CHECK(observed.planning.waiting_seconds(WaitCause::cycle) ==
              doctest::Approx(observed.flow.waiting_by_displacement()));
        CHECK(observed.planning.longest_standstill() > 5);
        CHECK(observed.planning.longest_standstill() <= simulation.time());
        const auto length = cycles.longest_seconds;
        simulation.toggle_mover(0);
        observed.tick(simulation);
        cycles = observed.planning.cycles();
        CHECK(cycles.found == 1);
        CHECK(cycles.longest_seconds == doctest::Approx(length + 0.005));
        CHECK(simulation.wait_graph().cycles().empty());
        for (int tick = 0; tick < 400; ++tick)
            observed.tick(simulation);
        CHECK(observed.planning.cycles().longest_seconds == doctest::Approx(length + 0.005));
    }
}

TEST_CASE("a mover before a parked one is a seal, whether steering or corridor traffic holds it") {
    for (const bool traffic : {false, true}) {
        CAPTURE(traffic);
        auto motion = plain_reciprocal(true);
        motion.corridor_traffic = traffic;
        auto simulation = corridor(motion, 1043.5f);
        Observed observed;
        while (!stands(simulation, 1) || simulation.ticks() < 5) {
            REQUIRE(simulation.ticks() < 2000);
            observed.tick(simulation);
        }
        const auto graph = simulation.wait_graph();
        CHECK(graph.holders(1) == std::vector<std::size_t>{0});
        CHECK(graph.holders(0).empty());
        CHECK(graph.cycles().empty());
        CHECK(simulation.fleet().movers[1].coordination.corridor_waiting == traffic);
        CHECK(wait_causes(simulation, graph, {})[1] == WaitCause::seal);
        CHECK(observed.planning.seals().found == 1);
        for (int tick = 0; tick < 1000; ++tick)
            observed.tick(simulation);
        CHECK(observed.planning.seals().found == 1);
        CHECK(observed.planning.seals().late == 1);
        CHECK(observed.planning.cycles().found == 0);
        CHECK(observed.planning.waiting_seconds(WaitCause::seal) ==
              doctest::Approx(observed.flow.waiting_by_displacement()));
        REQUIRE(simulation.move_to(0, {300, 900}));
        for (int tick = 0; tick < 2000 && simulation.fleet().movers[1].moving(); ++tick)
            observed.tick(simulation);
        CHECK_FALSE(simulation.fleet().movers[1].moving());
        CHECK(observed.planning.seals().longest_seconds < 7);
    }
}

TEST_CASE("a wait takes the worst end of its chain: a cycle over a seal over a mover on its way") {
    auto blueprint = load_blueprint(test::fixture_blueprint("test-environment"));
    REQUIRE(blueprint.movers.size() >= 6);
    Simulation simulation(blueprint);
    simulation.set_workload(false);
    const auto &movers = simulation.fleet().movers;
    std::size_t going = movers.size();
    for (std::size_t i = 0; i < movers.size() && going == movers.size(); ++i)
        for (std::size_t j = 0; j < movers.size() && going == movers.size(); ++j)
            if (i != j && simulation.move_to(i, {movers[j].parking.x + 1, movers[j].parking.y}))
                going = i;
    REQUIRE(going < movers.size());
    std::vector<std::size_t> others;
    for (std::size_t i = 0; i < movers.size(); ++i)
        if (i != going)
            others.push_back(i);
    kinetra::WaitForGraph graph(movers.size());
    graph.add_wait(others[0], others[1]);
    graph.add_wait(others[1], going);
    const auto on_its_way = wait_causes(simulation, graph, graph.cycles());
    CHECK(on_its_way[others[0]] == WaitCause::congestion);
    CHECK(on_its_way[others[1]] == WaitCause::congestion);
    CHECK(on_its_way[going] == WaitCause::unnamed);
    graph.add_wait(others[1], others[2]);
    CHECK(wait_causes(simulation, graph, graph.cycles())[others[0]] == WaitCause::seal);
    graph.add_wait(others[2], others[3]);
    graph.add_wait(others[3], others[2]);
    const auto cycles = graph.cycles();
    REQUIRE(cycles.size() == 1);
    const auto behind = wait_causes(simulation, graph, cycles);
    for (std::size_t i = 0; i < 4; ++i)
        CHECK(behind[others[i]] == WaitCause::cycle);
    CHECK(behind[others[4]] == WaitCause::unnamed);
}

TEST_CASE("asking for the wait-for graph every tick changes nothing in the run") {
    for (const bool policies : {false, true}) {
        CAPTURE(policies);
        auto motion = reciprocal(true);
        motion.route_recovery = motion.parking_traffic = motion.junction_traffic = motion.corridor_traffic =
            motion.predictive_passing = motion.make_way = motion.departure_check = motion.right_of_way =
                policies;
        const auto blueprint = load_blueprint(test::fixture_blueprint("test-environment"));
        Simulation watched(blueprint, 3), alone(blueprint, 3);
        for (auto *simulation : {&watched, &alone}) {
            simulation->configure_motion(motion);
            simulation->run();
        }
        Observed observed;
        for (int tick = 0; tick < 4000; ++tick) {
            observed.tick(watched);
            alone.tick();
        }
        CHECK(watched.fingerprint() == alone.fingerprint());
        double causes = 0;
        for (std::size_t cause = 0; cause < wait_cause_count; ++cause)
            causes += observed.planning.waiting_seconds(WaitCause(cause));
        CHECK(causes == doctest::Approx(observed.flow.waiting_by_displacement()));
    }
}

TEST_CASE("empty travel is the way to a product and back, not the way with one") {
    Simulation simulation(load_blueprint(test::fixture_blueprint("test-environment")), 5);
    simulation.configure_motion(reciprocal(true));
    simulation.run();
    Observed observed;
    double with_product = 0;
    std::vector<double> before(simulation.fleet().movers.size());
    for (int tick = 0; tick < 12000; ++tick) {
        observed.tick(simulation);
        for (std::size_t i = 0; i < before.size(); ++i) {
            const auto &mover = simulation.fleet().movers[i];
            for (const auto &product : simulation.production().products())
                if (product.id == mover.product && product.step > 0)
                    with_product += mover.distance - before[i];
            before[i] = mover.distance;
        }
    }
    double driven = 0;
    for (const auto &mover : simulation.fleet().movers)
        driven += mover.distance;
    CHECK(with_product > 0);
    CHECK(observed.planning.empty_travel() > 0);
    CHECK(observed.planning.empty_travel() + with_product == doctest::Approx(driven));
}

TEST_CASE("each remedy's timer counts its firings, and only its own") {
    auto motion = test::with_original();
    auto plain = corridor(motion);
    motion.route_recovery = true;
    auto recovering = corridor(motion);
    for (int tick = 0; tick < 3000; ++tick)
        for (auto *simulation : {&plain, &recovering})
            simulation->tick();
    const auto &replanned = plain.fleet().timers;
    CHECK(replanned.replans > 10);
    CHECK(replanned.route_recoveries == 0);
    CHECK(recovering.fleet().timers.route_recoveries > 0);
    for (const auto *simulation : {&plain, &recovering}) {
        CHECK(simulation->fleet().timers.corridor_recoveries == 0);
        CHECK(simulation->fleet().timers.stranded == 0);
        CHECK(simulation->fleet().timers.departures == 0);
    }
}

TEST_CASE("planning metrics reject invalid limits and a simulation they did not start with") {
    CHECK_THROWS_AS(PlanningMetrics({.progress_distance = 0}), std::invalid_argument);
    CHECK_THROWS_AS(PlanningMetrics({.resolved_seconds = std::nan("")}), std::invalid_argument);
    auto simulation = corridor(reciprocal(true));
    FlowMetrics flow;
    PlanningMetrics planning;
    flow.observe(simulation);
    CHECK_THROWS_AS(planning.observe(simulation, flow.windows()), std::invalid_argument);
}

namespace {
MotionSettings every_policy(MotionSettings motion = reciprocal(true)) {
    motion.heatmap = false;
    motion.route_recovery = motion.parking_traffic = motion.junction_traffic = motion.corridor_traffic =
        motion.predictive_passing = motion.make_way = motion.departure_check = motion.right_of_way = true;
    return motion;
}

Simulation factory(const MotionSettings &motion, std::uint32_t seed) {
    Simulation simulation(load_blueprint(test::fixture_blueprint("test-environment")), seed);
    simulation.configure_motion(motion);
    simulation.run();
    return simulation;
}

std::vector<std::vector<std::size_t>> holders_of_all(const Simulation &simulation) {
    const auto graph = simulation.wait_graph();
    std::vector<std::vector<std::size_t>> result;
    for (std::size_t mover = 0; mover < graph.agents(); ++mover)
        result.push_back(graph.holders(mover));
    return result;
}

void drive_until_head_on(Simulation &simulation, Observed &observed) {
    while (simulation.wait_graph().cycles().empty()) {
        REQUIRE(simulation.ticks() < 2000);
        observed.tick(simulation);
    }
}
}

TEST_CASE("only a mover that stands short of its goal waits, in its last 10 mm for one that holds it") {
    for (const auto &motion :
         {every_policy(plain_reciprocal(true)), test::with_planner_off(every_policy())}) {
        CAPTURE(motion.path_planning);
        std::size_t waits = 0;
        test::PolicyWork work;
        for (const std::uint32_t seed : {1U, 2U, 3U}) {
            CAPTURE(seed);
            auto simulation = factory(motion, seed);
            for (int tick = 0; tick < 12000; ++tick) {
                simulation.tick();
                work.observe(simulation);
                const auto graph = simulation.wait_graph();
                const auto &movers = simulation.fleet().movers;
                REQUIRE(graph.agents() == movers.size());
                for (const auto &wait : graph.waits()) {
                    ++waits;
                    const auto &mover = movers[wait.from];
                    REQUIRE(wait.from != wait.to);
                    REQUIRE(mover.moving());
                    REQUIRE_FALSE(mover.operator_held);
                    if (kinetra::distance(mover.body.position, mover.destination) <= 10)
                        REQUIRE(std::ranges::any_of(simulation.motion().bound_by(), [&](const auto &bound) {
                            return bound.from == wait.from && bound.to == wait.to;
                        }));
                    REQUIRE(kinetra::length(mover.body.velocity) * 200 < 10.001f);
                }
            }
        }
        CHECK(waits > 0);
        if (!motion.path_planning)
            CHECK_MESSAGE(work.route_recoveries > 0, "No mover ever planned a route again");
    }
}

TEST_CASE("a mover that traffic stops waits for the one that has the way, its recovery's partner included") {
    for (const std::string_view name : {"corridor-passing", "junction-crossing", "corridor-recovery"}) {
        CAPTURE(name);
        const auto path = test::showcase_blueprint(name);
        Simulation simulation(load_blueprint(path), 7);
        const auto scenario = load_scenario(path);
        REQUIRE(scenario);
        apply_scenario(*scenario, simulation);
        simulation.run();
        std::size_t stopped = 0, recovering = 0;
        for (int tick = 0; tick < 6000; ++tick) {
            simulation.tick();
            const auto graph = simulation.wait_graph();
            for (std::size_t mover = 0; mover < 2; ++mover) {
                if (!stands(simulation, mover))
                    continue;
                const std::vector<std::size_t> other{1 - mover};
                const auto &coordination = simulation.fleet().movers[mover].coordination;
                if (coordination.junction_waiting || coordination.corridor_waiting) {
                    ++stopped;
                    REQUIRE(graph.holders(mover) == other);
                }
                if (const auto partner = simulation.traffic().recovery_partner(mover)) {
                    ++recovering;
                    REQUIRE(*partner == other[0]);
                    REQUIRE(graph.holders(mover) == other);
                }
            }
        }
        CHECK(stopped > 0);
        CHECK((recovering > 0) == (name == "corridor-recovery"));
    }
}

TEST_CASE("a mover held by the operator waits for nobody and seals the one behind it") {
    auto simulation = corridor(test::with_planner_off());
    Observed observed;
    drive_until_head_on(simulation, observed);
    simulation.toggle_mover(0);
    observed.tick(simulation);
    while (!stands(simulation, 1)) {
        CHECK(simulation.wait_graph().waits().empty());
        CHECK(observed.planning.seals().found == 0);
        REQUIRE(simulation.ticks() < 4000);
        observed.tick(simulation);
    }
    REQUIRE(simulation.fleet().movers[0].operator_held);
    const auto graph = simulation.wait_graph();
    CHECK(graph.holders(0).empty());
    CHECK(graph.holders(1) == std::vector<std::size_t>{0});
    CHECK(wait_causes(simulation, graph, graph.cycles())[1] == WaitCause::seal);
    CHECK(observed.planning.seals().found == 1);
}

TEST_CASE("a wait behind a mover being processed is processing: over congestion, under a seal") {
    auto simulation = factory(reciprocal(true), 5);
    const auto &movers = simulation.fleet().movers;
    std::optional<std::size_t> processed, going, idle;
    while (!processed || !going || !idle) {
        REQUIRE(simulation.ticks() < 40000);
        simulation.tick();
        processed = going = idle = std::nullopt;
        for (const auto &product : simulation.production().products())
            if (product.state == ProductState::processing && product.mover)
                processed = product.mover;
        for (std::size_t i = 0; i < movers.size(); ++i) {
            if (movers[i].moving() && !movers[i].operator_held)
                going = i;
            if (movers[i].lifecycle == MoverLifecycle::idle && !movers[i].product)
                idle = i;
        }
    }
    std::vector<std::size_t> waiters;
    for (std::size_t i = 0; i < movers.size(); ++i)
        if (i != *processed && i != *going && i != *idle)
            waiters.push_back(i);
    REQUIRE(waiters.size() >= 3);
    kinetra::WaitForGraph graph(movers.size());
    graph.add_wait(waiters[2], waiters[1]);
    graph.add_wait(waiters[1], waiters[0]);
    graph.add_wait(waiters[0], *going);
    CHECK(wait_causes(simulation, graph, {})[waiters[2]] == WaitCause::congestion);
    graph.add_wait(waiters[0], *processed);
    for (std::size_t i = 0; i < 3; ++i)
        CHECK(wait_causes(simulation, graph, {})[waiters[i]] == WaitCause::processing);
    graph.add_wait(waiters[1], *idle);
    const auto causes = wait_causes(simulation, graph, {});
    CHECK(causes[waiters[0]] == WaitCause::processing);
    CHECK(causes[waiters[1]] == WaitCause::seal);
    CHECK(causes[waiters[2]] == WaitCause::seal);
    CHECK(causes[*processed] == WaitCause::unnamed);
}

TEST_CASE("a new goal ends a cycle, and the same pair standing on is a new one") {
    auto simulation = corridor(plain_reciprocal(true));
    Observed observed;
    drive_until_head_on(simulation, observed);
    for (int tick = 0; tick < 100; ++tick)
        observed.tick(simulation);
    REQUIRE(observed.planning.cycles().found == 1);
    CHECK(observed.planning.cycles().longest_seconds == doctest::Approx(0.5));
    REQUIRE(simulation.move_to(1, {320, 700}));
    for (int tick = 0; tick < 60; ++tick)
        observed.tick(simulation);
    REQUIRE(simulation.wait_graph().cycles() == Cycles{{0, 1}});
    CHECK(observed.planning.cycles().found == 2);
    CHECK(observed.planning.cycles().late == 0);
    CHECK(observed.planning.cycles().longest_seconds == doctest::Approx(0.505));
}

TEST_CASE("a new goal ends a cycle in a lane of two cells, and the same pair standing on is a new one") {
    auto simulation = test::swapping_in_a_two_cell_lane(test::with_planner_off());
    Observed observed;
    drive_until_head_on(simulation, observed);
    for (int tick = 0; tick < 100; ++tick)
        observed.tick(simulation);
    REQUIRE(observed.planning.cycles().found == 1);
    CHECK(observed.planning.cycles().longest_seconds == doctest::Approx(0.5));
    REQUIRE(simulation.move_to(1, {120, 100}));
    for (int tick = 0; tick < 60; ++tick)
        observed.tick(simulation);
    REQUIRE(simulation.wait_graph().cycles() == Cycles{{0, 1}});
    CHECK(observed.planning.cycles().found == 2);
    CHECK(observed.planning.cycles().late == 0);
    CHECK(observed.planning.cycles().longest_seconds == doctest::Approx(0.505));
}

TEST_CASE("a cycle open for exactly the limit is not late, one tick more is, at whichever tick it closed") {
    for (const int head_start : {0, 1, 2, 3, 5, 8, 13, 21, 34, 55}) {
        CAPTURE(head_start);
        auto simulation = corridor(plain_reciprocal(true));
        Observed observed;
        drive_until_head_on(simulation, observed);
        for (int tick = 0; tick < head_start; ++tick)
            observed.tick(simulation);
        observed.planning.start(simulation, observed.flow.windows());
        for (int tick = 0; tick < 201; ++tick)
            observed.tick(simulation);
        REQUIRE(observed.planning.cycles().found == 1);
        CHECK(observed.planning.cycles().longest_seconds == doctest::Approx(1));
        CHECK(observed.planning.cycles().late == 0);
        observed.tick(simulation);
        CHECK(observed.planning.cycles().late == 1);
    }
}

TEST_CASE("a cycle in a lane of two cells is late one tick after the limit, at whichever tick it closed") {
    for (const int head_start : {0, 1, 2, 3, 5, 8, 13, 21, 34, 55}) {
        CAPTURE(head_start);
        auto simulation = test::swapping_in_a_two_cell_lane(test::with_planner_off());
        Observed observed;
        drive_until_head_on(simulation, observed);
        for (int tick = 0; tick < head_start; ++tick)
            observed.tick(simulation);
        observed.planning.start(simulation, observed.flow.windows());
        for (int tick = 0; tick < 201; ++tick)
            observed.tick(simulation);
        REQUIRE(observed.planning.cycles().found == 1);
        CHECK(observed.planning.cycles().longest_seconds == doctest::Approx(1));
        CHECK(observed.planning.cycles().late == 0);
        observed.tick(simulation);
        CHECK(observed.planning.cycles().late == 1);
    }
}

TEST_CASE("the causes add up to the waiting wherever the measurement starts, inside a waiting window too") {
    for (const int offset : {0, 1, 7, 10, 19}) {
        CAPTURE(offset);
        auto simulation = test::swapping_in_a_two_cell_lane(test::with_planner_off());
        Observed observed;
        drive_until_head_on(simulation, observed);
        while (simulation.ticks() % 20 != 0 || observed.flow.waiting_by_displacement() < 0.35) {
            REQUIRE(simulation.ticks() < 6000);
            observed.tick(simulation);
        }
        for (int tick = 0; tick < offset; ++tick)
            observed.tick(simulation);
        const double before = observed.flow.waiting_by_displacement();
        observed.planning.start(simulation, observed.flow.windows());
        std::size_t in_a_cycle = 0;
        for (int tick = 0; tick < 400; ++tick) {
            observed.tick(simulation);
            in_a_cycle += simulation.wait_graph().cycles().size();
        }
        REQUIRE(in_a_cycle == 400);
        double causes = 0;
        for (std::size_t cause = 0; cause < wait_cause_count; ++cause)
            causes += observed.planning.waiting_seconds(WaitCause(cause));
        CHECK(observed.flow.waiting_by_displacement() - before > 1);
        CHECK(causes == doctest::Approx(observed.flow.waiting_by_displacement() - before));
    }
}

TEST_CASE("a measurement counts from its start: no standstill is longer than the time measured") {
    auto simulation = test::swapping_in_a_two_cell_lane(test::with_planner_off());
    Observed observed;
    drive_until_head_on(simulation, observed);
    while (simulation.ticks() % 20 != 0 || observed.planning.cycles().longest_seconds < 3) {
        REQUIRE(simulation.ticks() < 6000);
        observed.tick(simulation);
    }
    REQUIRE(observed.planning.longest_standstill() > 2);
    observed.planning.start(simulation, observed.flow.windows());
    CHECK(observed.planning.longest_standstill() == 0);
    CHECK(observed.planning.cycles().found == 0);
    CHECK(observed.planning.empty_travel() == 0);
    std::size_t in_a_cycle = 0;
    for (int tick = 0; tick < 200; ++tick) {
        observed.tick(simulation);
        in_a_cycle += simulation.wait_graph().cycles().size();
    }
    REQUIRE(in_a_cycle == 200);
    CHECK(observed.planning.cycles().found == 1);
    CHECK(observed.planning.cycles().longest_seconds <= 1);
    CHECK(observed.planning.longest_standstill() >= 0.9);
    CHECK(observed.planning.longest_standstill() <= doctest::Approx(1));
}

TEST_CASE(
    "a copied and a restored simulation give the same wait-for graph, and count their timers from zero") {
    auto simulation = test::swapping_in_a_two_cell_lane(test::with_planner_off());
    Observed observed;
    drive_until_head_on(simulation, observed);
    while (simulation.fleet().timers.replans < 3) {
        REQUIRE(simulation.ticks() < 6000);
        simulation.tick();
    }
    std::stringstream stored;
    simulation.store(stored);
    auto restored = Simulation::restored(stored);
    auto copied = simulation;
    CHECK(restored.fingerprint() == simulation.fingerprint());
    CHECK(restored.fleet().timers.replans == 0);
    CHECK(holders_of_all(copied) == holders_of_all(simulation));
    std::size_t waits = 0, in_a_cycle = 0;
    for (int tick = 0; tick < 200; ++tick) {
        simulation.tick();
        restored.tick();
        copied.tick();
        waits += simulation.wait_graph().waits().size();
        in_a_cycle += simulation.wait_graph().cycles().size();
        REQUIRE(holders_of_all(restored) == holders_of_all(simulation));
        REQUIRE(holders_of_all(copied) == holders_of_all(simulation));
    }
    CHECK(waits > 0);
    REQUIRE(in_a_cycle == 200);
}

TEST_CASE("planning metrics refuse every limit that is not positive and finite") {
    for (const float distance : {-1.f, std::numeric_limits<float>::infinity(), std::nanf("")})
        CHECK_THROWS_AS(PlanningMetrics({.progress_distance = distance}), std::invalid_argument);
    for (const double seconds : {0.0, -1.0, std::numeric_limits<double>::infinity()})
        CHECK_THROWS_AS(PlanningMetrics({.resolved_seconds = seconds}), std::invalid_argument);
}

namespace {
MotionSettings on_graph(MotionSettings motion) {
    motion.planning.wait_for_graph = true;
    return motion;
}

std::size_t yielding(const Simulation &simulation) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i)
        count += simulation.fleet().yields_to_cycle(i) ? 1U : 0U;
    return count;
}

void drive_until_yielding(Simulation &simulation) {
    while (yielding(simulation) == 0) {
        REQUIRE(simulation.ticks() < 4000);
        simulation.tick();
    }
}

std::size_t blocked_detours(bool detour_clearance,
                            const MotionSettings &driven = every_policy(plain_reciprocal(true))) {
    std::size_t planned = 0, blocked = 0;
    for (const std::uint32_t seed : {1U, 2U, 3U}) {
        auto simulation = factory(driven, seed);
        auto motion = simulation.motion_settings();
        motion.planning.detour_clearance = detour_clearance;
        const auto step = detail::per_tick_settings(motion, simulation.blueprint().length_scale);
        for (int tick = 0; tick < 12000; ++tick) {
            simulation.tick();
            if (tick % 200 != 0)
                continue;
            for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i) {
                auto fleet = simulation.fleet();
                auto &m = fleet.movers[i];
                if (!m.moving())
                    continue;
                m.detour = false;
                detail::recover_route(simulation.floor_plan(), fleet, step, i);
                if (!m.detour)
                    continue;
                ++planned;
                bool clear = true;
                kinetra::Vec2 from = m.body.position;
                for (const auto corner : m.route.route()) {
                    clear = clear && simulation.floor_plan().grid().clear(from, corner, m.body.half_extents);
                    from = corner;
                }
                for (std::size_t other = 0; other < fleet.movers.size(); ++other)
                    clear = clear && (other == i || !kinetra::swept_path_overlaps(
                                                        m.body.position, m.route.route(), m.body.half_extents,
                                                        fleet.movers[other].body));
                blocked += clear ? 0U : 1U;
            }
        }
    }
    CHECK(planned > 100);
    return blocked;
}
}

TEST_CASE("on the wait-for graph a head-on pair is parted within a second, and both reach their own goal") {
    for (const auto &motion : {on_graph(plain_reciprocal(true)), test::with_planner_off()}) {
        CAPTURE(motion.path_planning);
        auto simulation = corridor(motion);
        Observed observed;
        drive_until_head_on(simulation, observed);
        const auto closed = simulation.ticks();
        while (yielding(simulation) == 0) {
            REQUIRE(simulation.ticks() < closed + 200);
            observed.tick(simulation);
        }
        const std::vector<Vec2> goals{simulation.fleet().movers[0].destination,
                                      simulation.fleet().movers[1].destination};
        while (simulation.fleet().movers[0].moving() || simulation.fleet().movers[1].moving()) {
            REQUIRE(simulation.ticks() < closed + 6000);
            observed.tick(simulation);
            CHECK(simulation.fleet().movers[0].destination == goals[0]);
            CHECK(simulation.fleet().movers[1].destination == goals[1]);
        }
        CHECK(yielding(simulation) == 0);
        CHECK(observed.planning.cycles().found >= 1);
        CHECK(observed.planning.cycles().late == 0);
        CHECK(observed.planning.longest_standstill() < 5);
        CHECK(simulation.motion().collisions() == 0);
    }
}

TEST_CASE(
    "on the wait-for graph a free parked mover makes way within a second of the seal, without MAKE WAY") {
    auto planner_off = test::with_planner_off();
    planner_off.make_way = false;
    for (const auto &motion : {on_graph(plain_reciprocal(true)), planner_off}) {
        CAPTURE(motion.path_planning);
        auto simulation = corridor(motion, 1043.5f);
        REQUIRE_FALSE(simulation.motion_settings().make_way);
        Observed observed;
        while (observed.planning.seals().found == 0) {
            REQUIRE(simulation.ticks() < 2000);
            CHECK(simulation.fleet().movers[0].goal_source != GoalKind::making_way);
            observed.tick(simulation);
        }
        const auto closed = simulation.ticks();
        while (simulation.fleet().movers[0].goal_source != GoalKind::making_way) {
            REQUIRE(simulation.ticks() < closed + 200);
            observed.tick(simulation);
        }
        for (int tick = 0; tick < 6000 && simulation.fleet().movers[1].moving(); ++tick)
            observed.tick(simulation);
        CHECK_FALSE(simulation.fleet().movers[1].moving());
        CHECK(observed.planning.seals().late == 0);
        CHECK(simulation.motion().collisions() == 0);
    }
}

TEST_CASE("with path planning off a mover that yields in a corridor backs out round the corner") {
    auto simulation = corridor(test::with_planner_off());
    REQUIRE_FALSE(simulation.motion_settings().path_planning);
    drive_until_yielding(simulation);
    const std::size_t yielder = simulation.fleet().yields_to_cycle(0) ? 0 : 1;
    const auto way = simulation.fleet().yields[yielder]->route.route();
    CHECK(way.size() > 1);
    const float half = simulation.fleet().movers[yielder].body.half_extents.x;
    CHECK((way.back().x + half < 600 || way.back().x - half > 1600));
    for (int tick = 0; tick < 6000; ++tick)
        simulation.tick();
    for (const auto &mover : simulation.fleet().movers)
        CHECK_FALSE(mover.moving());
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("with path planning off 64 shifted head-on pairs in a corridor all part and reach their goals" *
          doctest::test_suite("long")) {
    std::mt19937 rng(1808);
    const auto shift = [&rng] { return (float(rng() % 2001) / 1000 - 1) * 130; };
    int parted = 0;
    for (int start = 0; start < 64; ++start) {
        CAPTURE(start);
        auto blueprint = load_blueprint(test::showcase_blueprint("corridor-passing"));
        for (auto &mover : blueprint.movers) {
            const float x = shift(), y = shift();
            mover.position = mover.position + Vec2{x, y};
        }
        Simulation simulation(blueprint);
        simulation.set_workload(false);
        simulation.configure_motion(test::with_planner_off());
        REQUIRE(simulation.move_to(0, {1900, 700}));
        REQUIRE(simulation.move_to(1, {300, 700}));
        simulation.run();
        Observed observed;
        for (int tick = 0; tick < 8000; ++tick)
            observed.tick(simulation);
        const auto &movers = simulation.fleet().movers;
        const auto cycles = observed.planning.cycles();
        const bool passes = cycles.found > 0 && cycles.late == 0 &&
                            observed.planning.longest_standstill() < 5 && !movers[0].moving() &&
                            !movers[1].moving() && simulation.motion().collisions() == 0;
        CHECK(passes);
        parted += passes ? 1 : 0;
    }
    CHECK(parted == 64);
}

TEST_CASE("a cycle through a mover that is almost at its goal is resolved too") {
    auto simulation = corridor(plain_reciprocal(true));
    Observed observed;
    drive_until_head_on(simulation, observed);
    const Vec2 near = simulation.fleet().movers[0].body.position + Vec2{5, 0};
    REQUIRE(simulation.move_to(0, near));
    for (int tick = 0; tick < 600; ++tick)
        simulation.tick();
    REQUIRE(simulation.fleet().movers[0].moving());
    REQUIRE_FALSE(stands(simulation, 0));
    REQUIRE(stands(simulation, 1));
    REQUIRE_FALSE(simulation.wait_graph().cycles().empty());
    simulation.configure_motion(on_graph(simulation.motion_settings()));
    for (int tick = 0; tick < 200 && yielding(simulation) == 0; ++tick)
        simulation.tick();
    CHECK(yielding(simulation) == 1);
    CHECK(simulation.fleet().movers[0].destination == near);
    for (int tick = 0; tick < 2000; ++tick)
        simulation.tick();
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("with path planning off a cycle through a mover that is almost at its goal is resolved") {
    auto simulation = corridor(test::with_planner_off());
    Observed observed;
    drive_until_head_on(simulation, observed);
    const Vec2 near = simulation.fleet().movers[0].body.position + Vec2{5, 0};
    REQUIRE(simulation.move_to(0, near));
    std::size_t almost_there = 0;
    for (int tick = 0; tick < 200 && yielding(simulation) == 0; ++tick) {
        simulation.tick();
        almost_there += simulation.fleet().movers[0].moving() && !stands(simulation, 0) &&
                        stands(simulation, 1) && !simulation.wait_graph().cycles().empty();
    }
    CHECK(almost_there > 0);
    CHECK(yielding(simulation) == 1);
    CHECK(simulation.fleet().movers[0].destination == near);
    for (int tick = 0; tick < 2000; ++tick)
        simulation.tick();
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("the wait-for graph moves no mover that the operator holds") {
    auto simulation = corridor(on_graph(reciprocal(true)));
    simulation.toggle_mover(0);
    const auto position = simulation.fleet().movers[0].body.position;
    for (int tick = 0; tick < 4000; ++tick) {
        simulation.tick();
        REQUIRE_FALSE(simulation.fleet().yields_to_cycle(0));
    }
    CHECK(simulation.fleet().movers[0].operator_held);
    CHECK(kinetra::distance(simulation.fleet().movers[0].body.position, position) < 1);
    CHECK(simulation.fleet().movers[1].moving());
    CHECK(stands(simulation, 1));
    const auto graph = simulation.wait_graph();
    CHECK(
        std::ranges::any_of(graph.waits(), [](const auto &wait) { return wait.from == 1 && wait.to == 0; }));
}

TEST_CASE("switching the wait-for graph off lets a yielding mover go on to its goal") {
    auto simulation = corridor(test::with_planner_off());
    drive_until_yielding(simulation);
    const auto goals =
        std::vector{simulation.fleet().movers[0].destination, simulation.fleet().movers[1].destination};
    simulation.configure_motion(test::with_original());
    CHECK(yielding(simulation) == 0);
    for (int tick = 0; tick < 1000; ++tick) {
        simulation.tick();
        REQUIRE(yielding(simulation) == 0);
    }
    for (const std::size_t i : {0U, 1U}) {
        CHECK(simulation.fleet().movers[i].destination == goals[i]);
        CHECK(simulation.fleet().movers[i].moving());
    }
}

TEST_CASE("under ORIGINAL a yielding mover goes on to its goal though the wait-for graph is still chosen") {
    auto motion = test::with_planner_off();
    motion.numerics.route_ties_by_travel = false;
    auto simulation = corridor(motion);
    drive_until_yielding(simulation);
    test::RunAndItsNamedTwin both(simulation, test::chosen_under(motion, SteeringProfile::original, false));
    CHECK(both.run().motion_settings().planning.wait_for_graph);
    CHECK(yielding(both.run()) == 0);
    for (const std::size_t i : {0U, 1U})
        CHECK(both.run().fleet().movers[i].moving());
    both.tick(2000);
    CHECK(yielding(both.run()) == 0);
    both.set(motion);
    int yielded = 0;
    for (int tick = 0; tick < 2000; ++tick) {
        both.tick(1);
        yielded += yielding(both.run()) > 0;
    }
    CHECK(yielded > 0);
}

TEST_CASE("in the factory a yielding mover keeps its goal and its product, and nothing touches") {
    std::size_t yields = 0;
    for (const std::uint32_t seed : {17U, 64U, 73U}) {
        CAPTURE(seed);
        auto simulation = factory(test::with_planner_off(every_policy()), seed);
        for (int tick = 0; tick < 24000; ++tick) {
            const auto before = simulation.fleet();
            simulation.tick();
            const auto &movers = simulation.fleet().movers;
            for (std::size_t i = 0; i < movers.size(); ++i) {
                if (!simulation.fleet().yields_to_cycle(i))
                    continue;
                ++yields;
                REQUIRE(movers[i].moving());
                if (before.yields_to_cycle(i)) {
                    REQUIRE(movers[i].destination == before.movers[i].destination);
                    REQUIRE(movers[i].product == before.movers[i].product);
                }
            }
        }
        CHECK(simulation.motion().collisions() == 0);
    }
    CHECK(yields > 0);
}

TEST_CASE("a detour planned for the mover's box is clear on every leg, one planned with a radius is not") {
    CHECK(blocked_detours(true) == 0);
    CHECK(blocked_detours(false) > 0);
}

TEST_CASE("with path planning off a detour planned for the mover's box is clear on every leg, one planned "
          "with a radius is not" *
          doctest::test_suite("long")) {
    const auto motion = test::with_planner_off(every_policy());
    CHECK(blocked_detours(true, motion) == 0);
    CHECK(blocked_detours(false, motion) > 0);
}

TEST_CASE("a mover wedged between a wall and a mover waits for that mover, and the pair is a cycle") {
    const kinetra::Vec2 beside_the_corner{562.5f, 625}, past_the_corner{1835, 430};
    const auto wedge = [&](float x, bool with_mover, bool with_wall) {
        auto blueprint = load_blueprint(test::fixture_blueprint("test-environment"));
        blueprint.movers = {blueprint.movers[4], blueprint.movers[6]};
        blueprint.movers[0].position = with_mover ? kinetra::Vec2{510, 490} : kinetra::Vec2{1200, 400};
        blueprint.movers[1].position = {x, 605};
        if (!with_wall)
            REQUIRE(std::erase_if(blueprint.zones, [](const auto &zone) { return zone.id == "D3"; }) == 1);
        auto motion = every_policy(plain_reciprocal(true));
        motion.path_planning = false;
        Simulation simulation(blueprint);
        simulation.set_workload(false);
        simulation.configure_motion(motion);
        if (with_mover)
            REQUIRE(simulation.move_to(0, beside_the_corner));
        REQUIRE(simulation.move_to(1, past_the_corner));
        simulation.run();
        return simulation;
    };
    for (const float x : {595.f, 598.f, 601.f}) {
        CAPTURE(x);
        for (const bool with_mover : {false, true}) {
            CAPTURE(with_mover);
            auto simulation = wedge(x, with_mover, !with_mover);
            for (int tick = 0; tick < 3000; ++tick)
                simulation.tick();
            CHECK_FALSE(simulation.fleet().movers[1].moving());
        }
        auto simulation = wedge(x, true, true);
        Observed observed;
        std::size_t both_stand = 0;
        for (int tick = 0; tick < 3000; ++tick) {
            observed.tick(simulation);
            if (!stands(simulation, 0) || !stands(simulation, 1))
                continue;
            ++both_stand;
            REQUIRE(simulation.wait_graph().cycles() == Cycles{{0, 1}});
        }
        CHECK(both_stand > 2900);
        CHECK(observed.planning.cycles().longest_seconds > 14.5);
        CHECK(observed.planning.waiting_seconds(WaitCause::cycle) ==
              doctest::Approx(observed.flow.waiting_by_displacement()));
    }
}

TEST_CASE("a mover that another keeps from the last millimeters to its goal waits for it") {
    for (const float short_of_it : {2.f, 5.f, 8.f}) {
        CAPTURE(short_of_it);
        Simulation simulation(load_blueprint(test::showcase_blueprint("corridor-passing")));
        simulation.set_workload(false);
        simulation.configure_motion(test::with_planner_off());
        REQUIRE(simulation.move_to(0, {900, 700}));
        REQUIRE(simulation.move_to(1, {1015 - short_of_it, 700}));
        simulation.run();
        Observed observed;
        for (int tick = 0; tick < 3000; ++tick)
            observed.tick(simulation);
        const auto &movers = simulation.fleet().movers;
        REQUIRE(movers[0].moving());
        REQUIRE_FALSE(movers[1].moving());
        CHECK(movers[0].body.position.x == doctest::Approx(900 - short_of_it));
        for (int tick = 0; tick < 100; ++tick) {
            observed.tick(simulation);
            REQUIRE(simulation.wait_graph().holders(0) == std::vector<std::size_t>{1});
        }
        CHECK(observed.planning.seals().found == 1);
        CHECK(observed.planning.seals().late == 1);
    }
}

TEST_CASE("a mover holds another on its route within the look-ahead, not at a corner past it") {
    const auto simulation = corridor(reciprocal(true));
    const auto motion =
        detail::per_tick_settings(simulation.motion_settings(), simulation.blueprint().length_scale);
    const float reach = detail::stall_observation(motion).lookahead;
    auto fleet = simulation.fleet();
    const kinetra::Vec2 half = fleet.movers[1].body.half_extents;
    const float touching = 2 * half.x + motion.clearance().x;
    const auto holder = [&](kinetra::Vec2 from, kinetra::Vec2 corner, kinetra::Vec2 end,
                            kinetra::Vec2 other) {
        fleet.movers[1].body.position = from;
        fleet.movers[1].route.follow({corner, end});
        fleet.movers[0].body.position = other;
        return detail::nearest_on_route(fleet, motion, 1);
    };
    for (int step = 0; step < 200; ++step) {
        CAPTURE(step);
        const kinetra::Vec2 from{300 + 1.37f * float(step), 400 + 0.73f * float(step)};
        const kinetra::Vec2 past{from.x + reach + touching + 1, from.y};
        CHECK_FALSE(holder(from, past, {past.x, past.y + 400}, past));
        CHECK(holder(from, past, {past.x, past.y + 400}, {past.x - 2, past.y}) == 0);
        const kinetra::Vec2 within{from.x + reach / 2, from.y};
        const kinetra::Vec2 beside{within.x, within.y + touching + reach / 2 - 1};
        CHECK(holder(from, within, {within.x, within.y + 400}, beside) == 0);
        CHECK_FALSE(holder(from, within, {within.x, within.y + 400}, {beside.x, beside.y + 2}));
    }
}

TEST_CASE("a wait behind a mover that waits for its turn is a turn, and a seal once the operator holds it") {
    auto simulation = factory(reciprocal(true), 5);
    const auto &movers = simulation.fleet().movers;
    std::optional<std::size_t> processed, queued;
    while (!processed || !queued) {
        REQUIRE(simulation.ticks() < 40000);
        simulation.tick();
        processed = queued = std::nullopt;
        for (const auto &product : simulation.production().products()) {
            if (!product.mover || movers[*product.mover].moving())
                continue;
            (product.state == ProductState::processing ? processed : queued) = product.mover;
        }
    }
    std::vector<std::size_t> waiters;
    for (std::size_t i = 0; i < movers.size(); ++i)
        if (i != *processed && i != *queued)
            waiters.push_back(i);
    REQUIRE(waiters.size() >= 2);
    kinetra::WaitForGraph graph(movers.size());
    graph.add_wait(waiters[1], waiters[0]);
    graph.add_wait(waiters[0], *processed);
    CHECK(wait_causes(simulation, graph, {})[waiters[1]] == WaitCause::processing);
    graph.add_wait(waiters[0], *queued);
    for (std::size_t i = 0; i < 2; ++i)
        CHECK(wait_causes(simulation, graph, {})[waiters[i]] == WaitCause::turn);
    for (const auto held : {*processed, *queued}) {
        auto stopped = simulation;
        stopped.toggle_mover(held);
        REQUIRE(stopped.fleet().movers[held].operator_held);
        CHECK(wait_causes(stopped, graph, {})[waiters[1]] == WaitCause::seal);
    }
}

namespace {
MotionSettings on_work(WorkAssignment assignment, bool planner_off = false) {
    auto motion = on_graph(every_policy());
    if (planner_off)
        motion = test::with_planner_off(motion);
    motion.planning.detour_clearance = true;
    motion.planning.assignment = assignment;
    return motion;
}

double travel_of_first_pairs(WorkAssignment assignment, std::uint32_t seed) {
    auto simulation = factory(on_work(assignment), seed);
    simulation.set_workload(false);
    for (int i = 0; i < 4; ++i)
        simulation.add_product(i % 2 == 0 ? ProductKind::trimmer : ProductKind::personalized);
    simulation.tick();
    double travel = 0;
    std::size_t pairs = 0;
    for (const auto &product : simulation.production().products()) {
        if (!product.mover)
            continue;
        ++pairs;
        const auto &m = simulation.fleet().movers[*product.mover];
        const auto &producer = simulation.production().producers()[*product.producer];
        const auto goal = simulation.floor_plan().processing_goal(producer.definition.processing_position);
        travel += kinetra::polyline_length(
            m.previous_position,
            simulation.floor_plan().grid().path(m.previous_position, goal, m.body.half_extents));
    }
    REQUIRE(pairs == 2);
    return travel;
}

std::size_t reassigned(Simulation &simulation, int ticks) {
    std::size_t changes = 0;
    std::map<std::uint64_t, std::size_t> before;
    std::map<std::uint64_t, bool> departed;
    for (int tick = 0; tick < ticks; ++tick) {
        simulation.tick();
        std::vector<std::size_t> carrying(simulation.fleet().movers.size());
        for (const auto &product : simulation.production().products()) {
            if (!product.mover) {
                REQUIRE(product.step == 0);
                continue;
            }
            ++carrying[*product.mover];
            REQUIRE(simulation.fleet().movers[*product.mover].product == product.id);
            if (const auto last = before.find(product.id);
                last != before.end() && last->second != *product.mover) {
                ++changes;
                REQUIRE(product.step == 0);
                REQUIRE_FALSE(departed[product.id]);
            }
            before[product.id] = *product.mover;
            const auto &m = simulation.fleet().movers[*product.mover];
            departed[product.id] = product.step > 0 || kinetra::distance(m.destination, m.parking) > 1;
        }
        for (std::size_t i = 0; i < carrying.size(); ++i)
            REQUIRE(carrying[i] == (simulation.fleet().movers[i].product ? 1U : 0U));
    }
    return changes;
}
}

TEST_CASE(
    "work assigned together travels no farther than work given to the nearest mover, and less on some") {
    bool less = false;
    for (std::uint32_t seed = 1; seed <= 3; ++seed) {
        const double together = travel_of_first_pairs(WorkAssignment::together, seed);
        const double nearest = travel_of_first_pairs(WorkAssignment::nearest, seed);
        CAPTURE(together);
        CAPTURE(nearest);
        CHECK(together <= nearest);
        less = less || together < nearest;
    }
    CHECK(less);
}

TEST_CASE("work assigned together is assigned again until its mover departs, and never after") {
    for (const bool planner_off : {false, true}) {
        CAPTURE(planner_off);
        std::size_t changes = 0;
        std::uint64_t recoveries = 0;
        for (const std::uint32_t seed : {1U, 2U}) {
            auto simulation = factory(on_work(WorkAssignment::together, planner_off), seed);
            changes += reassigned(simulation, 24000);
            CHECK(simulation.production().completed() > 5);
            CHECK(simulation.motion().collisions() == 0);
            recoveries += simulation.fleet().timers.route_recoveries;
        }
        CHECK(changes > 0);
        if (planner_off)
            CHECK(recoveries > 0);
        auto nearest = factory(on_work(WorkAssignment::nearest, planner_off), 1);
        CHECK(reassigned(nearest, 24000) == 0);
    }
}

TEST_CASE("work assigned together survives a stopped producer, a held mover and a change of the switch") {
    for (const bool planner_off : {false, true}) {
        CAPTURE(planner_off);
        auto simulation = factory(on_work(WorkAssignment::together, planner_off), 2);
        reassigned(simulation, 1500);
        for (std::size_t round = 0; round < 8; ++round) {
            CAPTURE(round);
            simulation.toggle_producer(round % simulation.production().producers().size());
            simulation.toggle_mover(round % simulation.fleet().movers.size());
            for (int tick = 0; tick < 700; ++tick)
                simulation.tick();
            simulation.toggle_producer(round % simulation.production().producers().size());
            simulation.toggle_mover(round % simulation.fleet().movers.size());
            simulation.configure_motion(
                on_work(round % 2 == 0 ? WorkAssignment::nearest : WorkAssignment::together, planner_off));
            for (int tick = 0; tick < 700; ++tick)
                simulation.tick();
        }
        const auto completed = simulation.production().completed();
        reassigned(simulation, 12000);
        CHECK(simulation.production().completed() > completed);
        if (planner_off)
            CHECK(simulation.fleet().timers.route_recoveries > 0);
    }
}

TEST_CASE("work that waits for a mover leaves a stopped producer, and a mover let go takes it") {
    Simulation simulation(load_blueprint(test::blueprint_directory() / "3840x2400.json"), 1);
    simulation.configure_motion(on_work(WorkAssignment::together));
    simulation.set_workload(false);
    simulation.run();
    const auto movers = simulation.fleet().movers.size();
    for (std::size_t i = 0; i < movers; ++i)
        simulation.toggle_mover(i);
    simulation.add_product(ProductKind::trimmer);
    simulation.tick();
    const auto &product = simulation.production().products().front();
    REQUIRE(product.producer);
    CHECK_FALSE(product.mover);
    const auto stopped = *product.producer;
    simulation.toggle_producer(stopped);
    simulation.tick();
    REQUIRE(product.producer);
    CHECK(*product.producer != stopped);
    CHECK(simulation.production().producers()[stopped].queue.empty());
    simulation.toggle_mover(movers - 1);
    simulation.tick();
    CHECK(product.mover == movers - 1);
    CHECK(simulation.fleet().movers[movers - 1].product == product.id);
}

TEST_CASE("a place where a mover stands is no departure, and a search around the movers finds none either") {
    for (const bool planner_off : {false, true}) {
        CAPTURE(planner_off);
        Simulation simulation(load_blueprint(test::blueprint_directory() / "3840x2400.json"), 4);
        simulation.configure_motion(on_work(WorkAssignment::together, planner_off));
        simulation.run();
        const auto step =
            detail::per_tick_settings(simulation.motion_settings(), simulation.blueprint().length_scale);
        const auto &floor = simulation.floor_plan();
        const auto &fleet = simulation.fleet();
        std::size_t taken = 0;
        test::PolicyWork work;
        for (int tick = 0; tick < 24000; ++tick) {
            simulation.tick();
            work.observe(simulation);
            if (tick % 1200 != 0)
                continue;
            for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
                const auto &m = fleet.movers[i];
                std::vector<const kinetra::Body *> standing;
                for (std::size_t j = 0; j < fleet.movers.size(); ++j)
                    if (j != i &&
                        (!fleet.movers[j].moving() || fleet.progress[j].no_progress >= step.obstruction))
                        standing.push_back(&fleet.movers[j].body);
                for (const auto &producer : simulation.production().producers()) {
                    const auto goal = floor.processing_goal(producer.definition.processing_position);
                    if (std::ranges::none_of(standing, [&](const kinetra::Body *other) {
                            return kinetra::swept_box_overlaps(
                                goal, goal, m.body.half_extents + floor.clearance(), *other);
                        }))
                        continue;
                    ++taken;
                    REQUIRE(detail::plan_route(floor, fleet, step, i, goal, true).empty());
                    const auto way = floor.grid().path(m.body.position, goal, m.body.half_extents);
                    REQUIRE_FALSE(way.empty());
                    REQUIRE(kinetra::route_around_boxes(floor.grid(), m.body.position, way, standing,
                                                        {.half_extents = m.body.half_extents,
                                                         .clearance = floor.clearance(),
                                                         .corner_margin = Vec2{3, 3} * floor.length_scale(),
                                                         .max_nodes = 256})
                                .empty());
                }
            }
        }
        CHECK(taken > 100);
        if (planner_off) {
            CHECK(work.passing > 0);
            CHECK(work.route_recoveries > 0);
        }
    }
}

TEST_CASE("a route around the movers near the way is the route around all movers") {
    const Simulation simulation(load_blueprint(test::blueprint_directory() / "8640x4800.json"), 1);
    const auto &floor = simulation.floor_plan();
    const auto clearance = floor.clearance();
    std::mt19937 random(7);
    std::uniform_real_distribution<float> x(0, floor.dimension().x), y(0, floor.dimension().y);
    std::size_t detours = 0, none = 0;
    for (int floor_number = 0; floor_number < 40; ++floor_number) {
        std::vector<kinetra::Body> bodies(std::size_t(80 + 8 * floor_number),
                                          simulation.fleet().movers.front().body);
        for (auto &body : bodies)
            body.position = {x(random), y(random)};
        std::vector<const kinetra::Body *> others;
        for (const auto &body : bodies)
            others.push_back(&body);
        auto mover = simulation.fleet().movers.front();
        const Vec2 half = mover.body.half_extents;
        for (int trip = 0; trip < 40; ++trip) {
            mover.body.position = {x(random), y(random)};
            const Vec2 goal{x(random), y(random)};
            const auto way = floor.grid().path(mover.body.position, goal, half);
            if (way.empty())
                continue;
            const auto around_all =
                kinetra::route_around_boxes(floor.grid(), mover.body.position, way, others,
                                            {.half_extents = half,
                                             .clearance = clearance,
                                             .corner_margin = Vec2{3, 3} * floor.length_scale(),
                                             .max_nodes = 256});
            const auto route = detail::clearance_route(floor, mover, goal, others, true);
            const bool straight = route.size() == 1 && way.size() > 1;
            REQUIRE((straight || route == around_all));
            detours += !straight && route != way;
            none += route.empty();
        }
    }
    CHECK(detours > 100);
    CHECK(none > 10);
}

namespace {
std::vector<Vec2> searched_departure(const Simulation &simulation, const detail::PerTickSettings &step,
                                     std::size_t mover, Vec2 goal) {
    const auto &floor = simulation.floor_plan();
    const auto &fleet = simulation.fleet();
    const auto &m = fleet.movers[mover];
    const Vec2 from = m.body.position;
    const auto inside = floor.closed_aisles_at(from);
    auto route = floor.grid().path(from, goal, m.body.half_extents, detail::route_ties(step.settings));
    if (route.empty())
        return {};
    std::vector<const kinetra::Body *> standing;
    for (std::size_t j = 0; j < fleet.movers.size(); ++j)
        if (const auto &other = fleet.movers[j];
            j != mover &&
            (!other.moving() || other.operator_held || fleet.progress[j].no_progress >= step.obstruction))
            standing.push_back(&other.body);
    const auto around = kinetra::route_around_boxes(floor.grid(), from, route, standing,
                                                    {.half_extents = m.body.half_extents,
                                                     .clearance = floor.clearance(),
                                                     .corner_margin = Vec2{3, 3} * floor.length_scale(),
                                                     .max_nodes = 256});
    if (!floor.crosses_closed(from, around, inside) || floor.crosses_closed(from, route, inside))
        route = around;
    if (!step.settings.path_planning && !route.empty())
        route = {goal};
    return floor.crosses_closed(from, route, inside) ? std::vector<Vec2>{} : route;
}

struct Departures {
    std::size_t covered{}, possible{};

    void compare(const Simulation &simulation) {
        const auto step =
            detail::per_tick_settings(simulation.motion_settings(), simulation.blueprint().length_scale);
        const auto &fleet = simulation.fleet();
        for (std::size_t i = 0; i < fleet.movers.size(); ++i)
            for (const Vec2 goal : simulation.floor_plan().processing_goals()) {
                const auto route = detail::plan_route(simulation.floor_plan(), fleet, step, i, goal, true);
                REQUIRE(route == searched_departure(simulation, step, i, goal));
                ++(route.empty() ? covered : possible);
            }
    }
};
}

TEST_CASE("a departure is the one a whole search finds, past closed aisles and after a floor change too") {
    for (const bool path_planning : {true, false})
        for (const auto *name : {"1680x960+", "3840x2400"}) {
            CAPTURE(path_planning);
            CAPTURE(name);
            MotionSettings motion;
            motion.path_planning = motion.planning.wait_for_graph = path_planning;
            Simulation simulation(load_blueprint(test::blueprint_directory() / (std::string(name) + ".json")),
                                  4);
            simulation.configure_motion(motion);
            simulation.run();
            Departures departures;
            const auto drive = [&] {
                for (int tick = 1; tick <= 1000; ++tick) {
                    simulation.tick();
                    if (tick % 500 == 0)
                        departures.compare(simulation);
                }
            };
            drive();
            const auto cells = simulation.floor_plan().presence().size();
            std::size_t closed = 0;
            for (std::size_t cell = cells / 3; cell < cells && closed < 2; ++cell)
                if (simulation.floor_plan().aisle_origin(int(cell)) &&
                    simulation.disrupt({DisruptionKind::aisle_block, cell, true}))
                    ++closed;
            REQUIRE(closed > 0);
            simulation.toggle_mover(0);
            drive();
            const auto &grid = simulation.floor_plan().grid();
            simulation = changed_floor(
                simulation,
                std::get<Edit>(resize_floor(simulation.blueprint(), grid.width() + 1, grid.height())).floor);
            REQUIRE(simulation.floor_plan().any_closed());
            drive();
            CHECK(departures.covered > 50);
            CHECK(departures.possible > 50);
        }
}

namespace {
MotionSettings parking_traffic(MotionSettings motion) {
    motion.parking_traffic = true;
    return motion;
}

class SealedPassage {
  public:
    SealedPassage(const Blueprint &blueprint, Vec2 beneficiary_goal, bool by_plans = false)
        : floor_(blueprint), traffic_(floor_), fleet_(Simulation(blueprint).fleet()),
          step_(detail::per_tick_settings(parking_traffic(on_graph(reciprocal(true))))) {
        step_.settings.planning.reservations = by_plans;
        send(0, beneficiary_goal);
    }

    void send(std::size_t mover, Vec2 goal) {
        auto now = goals();
        now.set(fleet_.movers[mover], goal);
    }
    void stage(std::size_t mover, Vec2 place) {
        auto &m = fleet_.movers[mover];
        m.body.position = m.destination = place;
        m.goal_source = GoalKind::parking_staging;
    }
    void place(std::size_t mover, Vec2 position) { fleet_.movers[mover].body.position = position; }
    void drive(std::size_t mover, float speed) {
        fleet_.movers[mover].body.velocity = {speed * step_.stop_speed, 0};
    }
    void break_down(std::size_t mover) { fleet_.movers[mover].operator_held = true; }
    void switch_path_planning_off() { step_.settings.path_planning = false; }
    detail::RouteProgress &progress(std::size_t mover) { return fleet_.progress[mover]; }
    bool yields(std::size_t mover) const { return fleet_.yields_to_cycle(mover); }
    bool yields_still(std::size_t mover) const { return yields(mover) && fleet_.yields[mover]->arrived; }
    Vec2 refuge(std::size_t mover) const { return fleet_.yields[mover]->route.route().back(); }
    void wait_for_each_other(std::uint64_t ticks) { wait_along({{0, 1}, {1, 0}}, ticks); }
    void wait_along(const std::vector<kinetra::DirectedEdge> &waits, std::uint64_t ticks) {
        kinetra::WaitForGraph graph(fleet_.movers.size());
        for (const auto &wait : waits)
            graph.add_wait(wait.from, wait.to);
        wait_in(graph, ticks);
    }
    std::string stored() const {
        std::ostringstream out;
        kinetra::StateWriter writer(out);
        make_way_.store_state(writer);
        make_way_.store_waits(writer, fleet_);
        return out.str();
    }
    unsigned remedies(std::size_t mover) const {
        std::istringstream lines(stored());
        std::string line;
        for (std::size_t waits = 0; std::getline(lines, line);)
            if (line.starts_with("wait ") && waits++ == mover)
                break;
        std::istringstream words(line);
        const std::vector<std::string> word{std::istream_iterator<std::string>(words), {}};
        return word.size() > 5 ? unsigned(std::stoul(word[word.size() - 5])) : 0;
    }
    std::size_t trips() const {
        std::istringstream lines(stored());
        std::size_t trips = 0;
        for (std::string line; std::getline(lines, line);)
            trips += line.starts_with("makeway.trip 1");
        return trips;
    }
    void switch_off() {
        auto now = goals();
        make_way_.forget_waits(now);
    }
    void store_and_restore() {
        std::istringstream in(stored());
        kinetra::StateReader reader(in);
        make_way_ = {};
        fleet_.yields.clear();
        make_way_.restore_state(reader, fleet_.movers.size());
        make_way_.restore_waits(reader, fleet_);
    }
    void steer() {
        fleet_.controls.assign(fleet_.movers.size(), std::nullopt);
        detail::MakeWay::steer_yields(floor_, fleet_, step_);
    }
    void coordinate_parking() { goals().coordinate_parking(); }
    void arrive(std::size_t mover) {
        auto &m = fleet_.movers[mover];
        m.body.position = m.destination;
        m.lifecycle = MoverLifecycle::idle;
        m.route.stop();
    }
    void keep_with_a_product(std::size_t mover) { fleet_.movers[mover].product = 1; }
    void wait_for(std::optional<std::size_t> holder, std::uint64_t ticks) {
        kinetra::WaitForGraph graph(fleet_.movers.size());
        if (holder)
            graph.add_wait(0, *holder);
        wait_in(graph, ticks);
    }
    void wait_in(const kinetra::WaitForGraph &graph, std::uint64_t ticks) {
        for (std::uint64_t tick = 0; tick < ticks; ++tick) {
            ++now_;
            auto now = goals();
            make_way_.observe(now, graph, {});
            make_way_.update(now, {}, shuttle_, stalls_);
        }
    }
    const Mover &mover(std::size_t index) const { return fleet_.movers[index]; }
    bool makes_way(std::size_t index) const { return mover(index).goal_source == GoalKind::making_way; }
    std::uint64_t retry() const { return step_.wait_retry; }

  private:
    detail::Goals goals() { return {floor_, fleet_, traffic_, passing_, log_, step_, now_}; }

    detail::FloorPlan floor_;
    detail::Traffic traffic_;
    detail::PredictivePassing passing_;
    detail::EventLog log_;
    detail::Fleet fleet_;
    detail::PerTickSettings step_;
    detail::MakeWay make_way_;
    detail::Shuttle shuttle_;
    detail::StallDetector stalls_{fleet_.movers.size()};
    std::uint64_t now_{};
};

Blueprint passage(float width, std::vector<Vec2> centers) {
    Blueprint floor;
    floor.name = "a passage with a bay and a side room";
    floor.dimension = {2200, 200 + width};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.zones = {{"before the bay", {0, 0}, {1000, 200}}, {"past the bay", {1200, 0}, {600, 200}}};
    for (std::size_t i = 0; i < centers.size(); ++i)
        floor.movers.push_back(
            {std::to_string(i), Model::apm4220, centers[i] - mover_spec(Model::apm4220).dimension / 2});
    return floor;
}
}

TEST_CASE("a mover that waits for its parking place makes way, and stays there while the place is taken") {
    const Vec2 parking{1900, 100}, in_the_lane{1100, 300};
    for (const bool taken : {true, false}) {
        CAPTURE(taken);
        SealedPassage scene(passage(200, {{900, 300}, parking, {2100, 100}}), {2100, 300});
        if (taken)
            scene.send(2, {1900, 300});
        scene.stage(1, in_the_lane);
        scene.wait_for(1, 1);
        REQUIRE(scene.makes_way(1));
        const Vec2 refuge = scene.mover(1).destination;
        CHECK(kinetra::distance(refuge, in_the_lane) > 100);
        scene.arrive(1);
        scene.arrive(0);
        scene.wait_for(std::nullopt, 3);
        if (taken) {
            CHECK(scene.mover(1).destination == refuge);
            scene.arrive(1);
            scene.wait_for(std::nullopt, 1);
            CHECK(scene.mover(1).goal_source == GoalKind::parking_staging);
        } else {
            CHECK(scene.mover(1).destination == parking);
            CHECK(scene.makes_way(1));
        }
    }
}

TEST_CASE("a mover whose trip out of the lane ends on the way still drives to its refuge") {
    const Vec2 parking{1900, 100}, in_the_lane{1100, 300}, on_the_way{1100, 250};
    SealedPassage scene(passage(200, {{900, 300}, parking, {2100, 100}}), {2100, 300});
    scene.send(2, {1900, 300});
    scene.stage(1, in_the_lane);
    scene.wait_for(1, 1);
    REQUIRE(scene.makes_way(1));
    const Vec2 refuge = scene.mover(1).destination;
    REQUIRE(kinetra::distance(refuge, on_the_way) > 100);
    scene.place(1, on_the_way);
    scene.send(0, {1900, 300});
    scene.wait_for(std::nullopt, 3);
    CHECK(scene.makes_way(1));
    CHECK(scene.mover(1).moving());
    CHECK(scene.mover(1).destination == refuge);
    scene.arrive(1);
    scene.wait_for(std::nullopt, 1);
    CHECK(scene.mover(1).goal_source == GoalKind::parking_staging);
    CHECK(scene.mover(1).body.position == refuge);
}

TEST_CASE("a mover that finds its refuge taken on the way goes on to its parking place") {
    const Vec2 parking{1900, 100}, in_the_lane{1100, 300};
    SealedPassage scene(passage(200, {{900, 300}, parking, {2100, 100}, {300, 300}}), {2100, 300});
    scene.send(2, {1900, 300});
    scene.stage(1, in_the_lane);
    scene.wait_for(1, 1);
    REQUIRE(scene.makes_way(1));
    scene.place(3, scene.mover(1).destination);
    scene.wait_for(std::nullopt, 1);
    REQUIRE(scene.mover(1).destination == in_the_lane);
    scene.arrive(1);
    scene.send(0, {300, 300});
    scene.wait_for(std::nullopt, 3);
    CHECK(scene.makes_way(1));
    CHECK(scene.mover(1).destination == parking);
}

TEST_CASE("a seal that lasts asks the mover that holds, not the nearest parked one on the route") {
    SealedPassage scene(passage(400, {{900, 500}, {1100, 300}, {1100, 500}}), {1700, 500});
    scene.keep_with_a_product(2);
    scene.wait_for(1, 1);
    CHECK_FALSE(scene.makes_way(1));
    scene.wait_for(1, scene.retry());
    CHECK(scene.makes_way(1));
}

TEST_CASE("a mover that made way while its parking place was taken drives home once the place is free") {
    const Vec2 parking{1900, 100}, in_the_lane{1100, 300};
    SealedPassage scene(passage(200, {{900, 300}, parking, {2100, 100}}), {2100, 300});
    scene.send(2, {1900, 300});
    scene.stage(1, in_the_lane);
    scene.wait_for(1, 1);
    REQUIRE(scene.makes_way(1));
    const Vec2 refuge = scene.mover(1).destination;
    scene.arrive(1);
    scene.arrive(0);
    scene.wait_for(std::nullopt, 3);
    scene.arrive(1);
    scene.wait_for(std::nullopt, 1);
    REQUIRE(scene.mover(1).goal_source == GoalKind::parking_staging);
    scene.coordinate_parking();
    CHECK(scene.mover(1).destination == refuge);
    scene.arrive(2);
    scene.coordinate_parking();
    CHECK(scene.mover(1).destination == parking);
    CHECK(scene.mover(1).goal_source == GoalKind::automatic);
    CHECK(scene.mover(1).moving());
}

TEST_CASE(
    "a mover held while it yields to a cycle stands still, and both reach their goal once it is freed") {
    auto simulation = corridor(test::with_planner_off());
    drive_until_yielding(simulation);
    const std::size_t yielder = simulation.fleet().yields_to_cycle(0) ? 0 : 1;
    const std::vector<Vec2> goals{simulation.fleet().movers[0].destination,
                                  simulation.fleet().movers[1].destination};
    for (int tick = 0; tick < 100; ++tick)
        simulation.tick();
    simulation.toggle_mover(yielder);
    const auto held_at = simulation.fleet().movers[yielder].body.position;
    for (int tick = 0; tick < 4000; ++tick) {
        simulation.tick();
        REQUIRE(simulation.fleet().movers[yielder].body.position == held_at);
    }
    simulation.toggle_mover(yielder);
    for (int tick = 0; tick < 12000; ++tick)
        simulation.tick();
    for (const std::size_t i : {0U, 1U}) {
        CAPTURE(i);
        CHECK_FALSE(simulation.fleet().movers[i].moving());
        CHECK(kinetra::distance(simulation.fleet().movers[i].body.position, goals[i]) < 1);
    }
    CHECK(yielding(simulation) == 0);
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE(
    "a new goal for a mover that yields to a cycle ends the yielding, and the mover reaches that goal") {
    auto simulation = corridor(test::with_planner_off());
    drive_until_yielding(simulation);
    const std::size_t yielder = simulation.fleet().yields_to_cycle(0) ? 0 : 1;
    const Vec2 behind = yielder == 0 ? Vec2{300, 300} : Vec2{1900, 1100};
    REQUIRE(simulation.move_to(yielder, behind));
    CHECK_FALSE(simulation.fleet().yields_to_cycle(yielder));
    const Vec2 goal = simulation.fleet().movers[yielder].destination;
    for (int tick = 0; tick < 12000 && simulation.fleet().movers[yielder].moving(); ++tick) {
        simulation.tick();
        REQUIRE(simulation.fleet().movers[yielder].destination == goal);
    }
    CHECK_FALSE(simulation.fleet().movers[yielder].moving());
    CHECK(kinetra::distance(simulation.fleet().movers[yielder].body.position, goal) < 1);
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("two shuttles through one corridor go on turning on the wait-for graph") {
    for (const auto &motion : {on_graph(plain_reciprocal(true)), test::with_planner_off()}) {
        CAPTURE(motion.path_planning);
        auto blueprint = load_blueprint(test::showcase_blueprint("corridor-passing"));
        Simulation simulation(blueprint);
        simulation.set_workload(false);
        simulation.configure_motion(motion);
        REQUIRE(simulation.shuttle(0, {1900, 700}));
        REQUIRE(simulation.shuttle(1, {300, 700}));
        simulation.run();
        Observed observed;
        std::vector<std::size_t> turns(2);
        std::size_t yields = 0;
        for (int tick = 0; tick < 96000; ++tick) {
            const std::vector<Vec2> before{simulation.fleet().movers[0].destination,
                                           simulation.fleet().movers[1].destination};
            observed.tick(simulation);
            yields += yielding(simulation);
            for (const std::size_t i : {0U, 1U})
                turns[i] += simulation.fleet().movers[i].destination == before[i] ? 0U : 1U;
        }
        CHECK(yields > 0);
        CHECK(turns[0] >= 6);
        CHECK(turns[1] >= 6);
        CHECK(observed.planning.cycles().late == 0);
        CHECK(observed.planning.longest_standstill() <= 10);
        CHECK(simulation.motion().collisions() == 0);
    }
}

TEST_CASE("with path planning off a shuttle comes back from its refuge round the corner, over 64 starts" *
          doctest::test_suite("long")) {
    std::mt19937 rng(1808);
    std::size_t behind_a_corner = 0;
    int turning = 0;
    for (int start = 0; start < 64; ++start) {
        CAPTURE(start);
        auto blueprint = load_blueprint(test::showcase_blueprint("corridor-passing"));
        for (auto &mover : blueprint.movers) {
            mover.position.x += (float(rng() % 2001) / 1000 - 1) * 130;
            (void)rng();
        }
        Simulation simulation(blueprint);
        simulation.set_workload(false);
        simulation.configure_motion(test::with_planner_off());
        REQUIRE(simulation.shuttle(0, {1900, 700}));
        REQUIRE(simulation.shuttle(1, {300, 700}));
        simulation.run();
        Observed observed;
        std::vector<std::size_t> turns(2);
        for (int tick = 0; tick < 10000; ++tick) {
            const auto before = simulation.fleet();
            observed.tick(simulation);
            for (const std::size_t i : {0U, 1U}) {
                const auto &mover = simulation.fleet().movers[i];
                turns[i] += mover.destination == before.movers[i].destination ? 0U : 1U;
                if (before.yields_to_cycle(i) && !simulation.fleet().yields_to_cycle(i) && mover.moving() &&
                    !simulation.floor_plan().grid().clear(mover.body.position, mover.destination,
                                                          mover.body.half_extents,
                                                          kinetra::RouteTies::travel)) {
                    ++behind_a_corner;
                    CHECK(mover.route.route().size() > 1);
                }
            }
        }
        const bool passes = turns[0] >= 2 && turns[1] >= 2 && observed.planning.longest_standstill() <= 10 &&
                            simulation.motion().collisions() == 0;
        CHECK(passes);
        turning += passes ? 1 : 0;
    }
    CHECK(behind_a_corner > 64);
    CHECK(turning == 64);
}

TEST_CASE("a remedy that finds nothing is tried again every 0.15 s, whatever the steps per second") {
    for (const unsigned rate : {200U, 400U, 800U, 1600U}) {
        CAPTURE(rate);
        Blueprint floor;
        floor.name = "a lane without a refuge";
        floor.dimension = {1400, 200};
        floor.cell_size = {200, 200};
        floor.mover_max_extent = 155;
        floor.producer_max_queue = 2;
        const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
        floor.movers = {{"waiting", Model::apm4220, Vec2{100, 100} - half},
                        {"parked", Model::apm4220, Vec2{700, 100} - half}};
        Simulation simulation(floor);
        simulation.set_workload(false);
        simulation.record_events(true);
        auto motion = on_graph(reciprocal(true));
        motion.steps_per_second = rate;
        simulation.configure_motion(motion);
        REQUIRE(simulation.move_to(0, {1300, 100}));
        simulation.run();
        for (unsigned tick = 0; tick < 6 * rate; ++tick)
            simulation.tick();
        std::vector<std::uint64_t> tried;
        for (const auto &event : simulation.event_log().events())
            if (event.kind == EventKind::make_way_unavailable)
                tried.push_back(event.tick);
        REQUIRE(tried.size() > 10);
        for (std::size_t i = 1; i < tried.size(); ++i)
            CHECK(tried[i] - tried[i - 1] == std::uint64_t(std::lround(0.15 * rate)));
        CHECK(simulation.fleet().movers[1].body.position == Vec2{700, 100});
    }
}

TEST_CASE("a head-on pair is parted within a second at every number of steps per second") {
    for (auto motion : {on_graph(plain_reciprocal(true)), test::with_planner_off()})
        for (const unsigned rate : {200U, 400U, 1600U}) {
            CAPTURE(motion.path_planning);
            CAPTURE(rate);
            motion.steps_per_second = rate;
            auto simulation = corridor(motion);
            Observed observed;
            for (unsigned tick = 0; tick < 20 * rate; ++tick)
                observed.tick(simulation);
            CHECK(observed.planning.cycles().found > 0);
            CHECK(observed.planning.cycles().late == 0);
            CHECK_FALSE(simulation.fleet().movers[0].moving());
            CHECK_FALSE(simulation.fleet().movers[1].moving());
            CHECK(simulation.motion().collisions() == 0);
        }
}

namespace {
bool has_detour_through_a_gap(Model model, float cell, bool along_x, bool for_box) {
    const auto turned = [along_x](Vec2 v) { return along_x ? Vec2{v.y, v.x} : v; };
    Blueprint floor;
    floor.name = "a wall with a gap of one cell";
    floor.dimension = {7 * cell, 7 * cell};
    floor.cell_size = {cell, cell};
    floor.mover_max_extent = 240;
    floor.producer_max_queue = 2;
    const Vec2 wall_size = turned({3 * cell, cell});
    const std::vector<Vec2> walls{turned({0, 3 * cell}), turned({4 * cell, 3 * cell})};
    floor.zones = {{"before the gap", walls[0], wall_size}, {"past the gap", walls[1], wall_size}};
    const Vec2 size = mover_spec(model).dimension;
    const Vec2 from{1.5f * cell, 1.5f * cell}, to = turned({1.5f * cell, 5.5f * cell});
    floor.movers = {{"mover", model, from - size / 2}};
    auto fleet = Simulation(floor).fleet();
    auto &mover = fleet.movers[0];
    mover.destination = to;
    mover.lifecycle = MoverLifecycle::moving;
    auto motion = reciprocal(true);
    motion.planning.detour_clearance = for_box;
    detail::recover_route(detail::FloorPlan(floor), fleet, detail::per_tick_settings(motion), 0);
    if (!mover.detour)
        return false;
    CHECK(kinetra::distance(mover.route.route().back(), to) < 0.1f);
    if (!for_box)
        return true;
    for (const Vec2 corner : walls) {
        kinetra::Body wall;
        wall.half_extents = wall_size / 2;
        wall.position = corner + wall_size / 2;
        CHECK_FALSE(kinetra::swept_path_overlaps(from, mover.route.route(), size / 2, wall));
    }
    return true;
}
}

TEST_CASE("a detour for the mover's box takes a gap that fits the box, and none that does not") {
    REQUIRE(mover_spec(Model::apm4350).dimension == Vec2{155, 235});
    CHECK_FALSE(has_detour_through_a_gap(Model::apm4350, 240, false, false));
    CHECK(has_detour_through_a_gap(Model::apm4350, 240, false, true));
    CHECK_FALSE(has_detour_through_a_gap(Model::apm4350, 240, true, true));
}

TEST_CASE("a detour planned for the mover's box goes wherever one planned with a radius goes") {
    for (const Model model : {Model::apm4220, Model::apm4330})
        for (const float cell : {200.f, 240.f})
            for (const bool along_x : {false, true}) {
                CAPTURE(int(model));
                CAPTURE(cell);
                CAPTURE(along_x);
                REQUIRE(has_detour_through_a_gap(model, cell, along_x, false));
                CHECK(has_detour_through_a_gap(model, cell, along_x, true));
            }
}

namespace {
bool has_detour_along_the_edge(Model model, bool far_edge, bool touching) {
    Blueprint floor;
    floor.name = "a wall that leaves one cell along the edge of the floor";
    floor.dimension = {1400, 1400};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 240;
    floor.producer_max_queue = 2;
    floor.zones = {{"wall", {far_edge ? 0.f : 200.f, 600}, {1200, 200}}};
    const Vec2 size = mover_spec(model).dimension, half = size / 2;
    const float beside = touching ? half.x : 300;
    const Vec2 from{far_edge ? 1400 - beside : beside, 300}, to{from.x, 1100};
    floor.movers = {{"mover", model, from - half}};
    auto fleet = Simulation(floor).fleet();
    auto &mover = fleet.movers[0];
    mover.destination = to;
    mover.lifecycle = MoverLifecycle::moving;
    auto motion = reciprocal(true);
    motion.planning.detour_clearance = true;
    detail::recover_route(detail::FloorPlan(floor), fleet, detail::per_tick_settings(motion), 0);
    for (const Vec2 corner : mover.route.route()) {
        CHECK(corner.x >= half.x);
        CHECK(corner.x <= 1400 - half.x);
    }
    return mover.detour;
}
}

TEST_CASE("a detour for the mover's box runs along the edge of the floor, and never over it") {
    REQUIRE(mover_spec(Model::apm4550).dimension.x > 200);
    for (const bool far_edge : {false, true})
        for (const bool touching : {false, true}) {
            CAPTURE(far_edge);
            CAPTURE(touching);
            CHECK(has_detour_along_the_edge(Model::apm4330, far_edge, touching));
            CHECK_FALSE(has_detour_along_the_edge(Model::apm4550, far_edge, touching));
        }
}

namespace {
struct Meddled {
    std::size_t yields{};
    std::uint64_t contacts{};
    std::vector<std::uint64_t> fingerprints;
};

Meddled meddle_with(Simulation simulation, std::uint32_t seed) {
    std::mt19937 random(seed);
    const auto draw = [&random](std::size_t count) { return std::size_t(random()) % count; };
    Meddled result;
    for (int tick = 0; tick < 8000; ++tick) {
        if (tick % 97 == 0) {
            const auto count = simulation.fleet().movers.size();
            std::size_t mover = draw(count);
            for (std::size_t i = 0; i < count; ++i)
                if (simulation.fleet().yields_to_cycle(i))
                    mover = i;
            const std::size_t action = draw(5);
            const float x = float(draw(1000)) / 1000, y = float(draw(1000)) / 1000;
            const Vec2 size = simulation.blueprint().dimension;
            if (action <= 1)
                simulation.toggle_mover(mover);
            else if (action == 2)
                simulation.move_to(mover, {size.x * x, size.y * y});
            else if (action == 3) {
                auto motion = simulation.motion_settings();
                motion.planning.wait_for_graph = !motion.planning.wait_for_graph;
                simulation.configure_motion(motion);
            } else {
                auto motion = simulation.motion_settings();
                motion.make_way = !motion.make_way;
                motion.parking_traffic = !motion.parking_traffic;
                simulation.configure_motion(motion);
            }
        }
        const auto before = simulation.fleet().movers;
        simulation.tick();
        result.yields += yielding(simulation);
        if (!simulation.motion_settings().planning.wait_for_graph)
            REQUIRE(yielding(simulation) == 0);
        for (std::size_t i = 0; i < before.size(); ++i)
            if (before[i].operator_held)
                REQUIRE(simulation.fleet().movers[i].body.position == before[i].body.position);
        if (tick % 1000 == 0)
            result.fingerprints.push_back(simulation.fingerprint());
    }
    result.contacts = simulation.motion().collisions();
    return result;
}
}

TEST_CASE(
    "holding, freeing, sending and switching while movers yield moves no held mover and causes no contact") {
    std::size_t yields = 0;
    for (const std::uint32_t seed : {1U, 2U, 3U, 4U}) {
        CAPTURE(seed);
        auto motion = on_graph(every_policy());
        motion.corridor_traffic = motion.right_of_way = motion.predictive_passing = false;
        Simulation shuttles(load_blueprint(test::showcase_blueprint("corridor-passing")), seed);
        shuttles.set_workload(false);
        shuttles.configure_motion(motion);
        REQUIRE(shuttles.shuttle(0, {1900, 700}));
        REQUIRE(shuttles.shuttle(1, {300, 700}));
        shuttles.run();
        for (const auto &simulation : {shuttles, factory(on_graph(every_policy()), seed)}) {
            const auto once = meddle_with(simulation, seed);
            CHECK(once.contacts == 0);
            yields += once.yields;
            CHECK(meddle_with(simulation, seed).fingerprints == once.fingerprints);
        }
    }
    CHECK(yields > 1000);
}

namespace {
Simulation on_two_lanes(float length, const std::vector<Vec2> &starts, const std::vector<Vec2> &goals,
                        const MotionSettings &motion = on_graph(reciprocal(true))) {
    Blueprint floor;
    floor.name = "movers on two lanes";
    floor.dimension = {length, 400};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    for (std::size_t i = 0; i < starts.size(); ++i)
        floor.movers.push_back(
            {std::to_string(i), Model::apm4330, starts[i] - mover_spec(Model::apm4330).dimension / 2});
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(motion);
    for (std::size_t i = 0; i < goals.size(); ++i)
        REQUIRE(simulation.move_to(i, goals[i]));
    simulation.run();
    return simulation;
}

Simulation yielding_into_a_third(const MotionSettings &motion = on_graph(plain_reciprocal(true))) {
    return on_two_lanes(1000, {{300, 300}, {100, 300}, {100, 100}, {700, 300}},
                        {{300, 100}, {900, 100}, {500, 100}, {100, 100}}, motion);
}

Simulation meeting_the_one_let_pass() {
    return on_two_lanes(1200, {{1100, 300}, {900, 300}, {700, 300}, {900, 100}, {1100, 100}},
                        {{700, 300}, {500, 100}, {1100, 100}, {900, 100}, {100, 300}},
                        on_graph(plain_reciprocal(true)));
}

Simulation two_yield_to_one() {
    return on_two_lanes(1200, {{900, 300}, {100, 100}, {1100, 100}, {500, 100}},
                        {{700, 100}, {900, 300}, {100, 300}, {1100, 100}}, test::with_planner_off());
}

std::size_t most_yields_for_one(const Simulation &simulation) {
    std::vector<std::size_t> yields(simulation.fleet().movers.size());
    for (const auto &yield : simulation.fleet().yields)
        if (yield)
            ++yields[yield->beneficiary];
    return *std::ranges::max_element(yields);
}

std::string stored(const Simulation &simulation) {
    std::ostringstream out;
    simulation.store(out);
    return out.str();
}

std::uint64_t most_remedies_of_one_wait(const Simulation &simulation) {
    std::uint64_t most = 0;
    std::istringstream lines(stored(simulation));
    for (std::string line; std::getline(lines, line);) {
        if (!line.starts_with("wait 1 "))
            continue;
        std::istringstream words(line);
        const std::vector<std::string> word{std::istream_iterator<std::string>(words), {}};
        REQUIRE(word.size() > 5);
        most = std::max<std::uint64_t>(most, std::stoull(word[word.size() - 5]));
    }
    return most;
}
}

TEST_CASE("a cycle whose remedy runs into a third mover is tried again until its movers progress") {
    auto simulation = yielding_into_a_third();
    Observed observed;
    for (int tick = 0; tick < 4000; ++tick)
        observed.tick(simulation);
    CHECK(observed.planning.cycles().found > 0);
    CHECK(observed.planning.cycles().late == 0);
    CHECK(observed.planning.longest_standstill() < 1);
    for (const auto &mover : simulation.fleet().movers)
        CHECK_FALSE(mover.moving());
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("with path planning off a cycle whose remedy runs into a third mover is tried again until its "
          "movers progress") {
    auto simulation =
        on_two_lanes(1000, {{300, 300}, {900, 300}, {500, 100}, {700, 100}, {700, 300}},
                     {{300, 100}, {500, 300}, {300, 300}, {500, 100}, {700, 100}}, test::with_planner_off());
    Observed observed;
    std::uint64_t remedies = 0, yields = 0;
    for (int tick = 0; tick < 4000; ++tick) {
        observed.tick(simulation);
        remedies = std::max(remedies, most_remedies_of_one_wait(simulation));
        yields += yielding(simulation);
    }
    CHECK_MESSAGE(remedies >= 2, "No wait ever got a second remedy");
    CHECK(yields > 0);
    CHECK(observed.planning.cycles().found > 0);
    CHECK(observed.planning.cycles().late == 0);
    CHECK(observed.planning.longest_standstill() < 1);
    for (const auto &mover : simulation.fleet().movers)
        CHECK_FALSE(mover.moving());
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("a snapshot at any tick of a wait that is still open goes on as the run does") {
    auto simulation = yielding_into_a_third(test::with_planner_off());
    std::size_t open = 0;
    for (int tick = 0; tick < 1600; ++tick) {
        simulation.tick();
        const auto text = stored(simulation);
        if (tick % 5 != 0 || text.find("\nwait 1 ") == std::string::npos)
            continue;
        CAPTURE(tick);
        ++open;
        std::istringstream in(text);
        auto again = Simulation::restored(in);
        REQUIRE(stored(again) == text);
        auto ran_on = simulation;
        for (int i = 0; i < 100; ++i) {
            ran_on.tick();
            again.tick();
        }
        REQUIRE(stored(again) == stored(ran_on));
    }
    CHECK(open > 0);
}

TEST_CASE("a mover that meets the one being let pass yields to it too, and all reach their goal") {
    auto simulation = meeting_the_one_let_pass();
    Observed observed;
    std::size_t most = 0;
    for (int tick = 0; tick < 4000; ++tick) {
        observed.tick(simulation);
        most = std::max(most, most_yields_for_one(simulation));
    }
    CHECK(most == 2);
    CHECK(observed.planning.cycles().found > 0);
    CHECK(observed.planning.cycles().late == 0);
    for (const auto &mover : simulation.fleet().movers)
        CHECK_FALSE(mover.moving());
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("with path planning off a mover that meets the one being let pass yields to it too, and all reach "
          "their goal") {
    auto simulation = on_two_lanes(1200, {{300, 300}, {700, 100}, {900, 300}},
                                   {{1100, 300}, {500, 100}, {100, 300}}, test::with_planner_off());
    Observed observed;
    std::size_t most = 0;
    for (int tick = 0; tick < 4000; ++tick) {
        observed.tick(simulation);
        most = std::max(most, most_yields_for_one(simulation));
    }
    CHECK(most == 2);
    CHECK(observed.planning.cycles().found > 0);
    CHECK(observed.planning.cycles().late == 0);
    for (const auto &mover : simulation.fleet().movers)
        CHECK_FALSE(mover.moving());
    CHECK(simulation.motion().collisions() == 0);
}

namespace {
void goes_on_after_a_snapshot(const Simulation &simulation) {
    CAPTURE(simulation.ticks());
    const auto text = stored(simulation);
    std::istringstream in(text);
    auto again = Simulation::restored(in);
    REQUIRE(stored(again) == text);
    auto ran_on = simulation;
    for (int i = 0; i < 600; ++i) {
        ran_on.tick();
        again.tick();
    }
    REQUIRE(stored(again) == stored(ran_on));
}

bool rests(const Simulation &simulation) {
    std::istringstream lines(stored(simulation));
    for (std::string line; std::getline(lines, line);) {
        if (!line.starts_with("wait 1 "))
            continue;
        std::istringstream words(line);
        const std::vector<std::string> word{std::istream_iterator<std::string>(words), {}};
        REQUIRE(word.size() > 4);
        if (std::stoull(word[word.size() - 4]) > simulation.ticks())
            return true;
    }
    return false;
}
}

TEST_CASE("a snapshot while two movers yield to one goes on as the run does") {
    auto simulation = meeting_the_one_let_pass();
    std::size_t twice = 0;
    for (int tick = 0; tick < 4000; ++tick) {
        simulation.tick();
        if (most_yields_for_one(simulation) == 2 && twice++ % 40 == 0)
            goes_on_after_a_snapshot(simulation);
    }
    CHECK(twice > 0);
}

TEST_CASE("with path planning off a snapshot while two movers yield to one goes on as the run does") {
    auto simulation = two_yield_to_one();
    std::size_t twice = 0;
    for (int tick = 0; tick < 4000; ++tick) {
        simulation.tick();
        if (most_yields_for_one(simulation) == 2 && twice++ % 40 == 0)
            goes_on_after_a_snapshot(simulation);
    }
    CHECK(twice > 0);
}

namespace {
Simulation with_one_row_more(const Simulation &simulation) {
    const auto &grid = simulation.floor_plan().grid();
    return changed_floor(
        simulation,
        std::get<Edit>(resize_floor(simulation.blueprint(), grid.width(), grid.height() + 1)).floor);
}

void goes_on_after_a_floor_change(const Simulation &simulation) {
    CAPTURE(simulation.ticks());
    auto changed = with_one_row_more(simulation);
    REQUIRE(changed.floor_changes().size() == 1);
    CHECK(yielding(changed) == 0);
    const auto &movers = simulation.fleet().movers;
    for (std::size_t i = 0; i < movers.size(); ++i)
        CHECK(changed.fleet().movers[i].destination == movers[i].destination);
    const auto text = stored(changed);
    std::istringstream in(text);
    auto again = Simulation::restored(in);
    REQUIRE(stored(again) == text);
    CHECK(again.floor_changes() == changed.floor_changes());
    for (int tick = 0; tick < 4000; ++tick) {
        changed.tick();
        again.tick();
    }
    CHECK(stored(again) == stored(changed));
    CHECK(changed.motion().contact_ticks() == 0);
    for (std::size_t i = 0; i < movers.size(); ++i) {
        CAPTURE(i);
        const auto &mover = changed.fleet().movers[i];
        CHECK_FALSE(mover.moving());
        CHECK(kinetra::distance(mover.body.position, movers[i].destination) < 1);
    }
}
}

TEST_CASE("a floor change during a yield and during a second yield lets every mover reach its own goal") {
    auto simulation = meeting_the_one_let_pass();
    std::size_t during_one = 0, during_two = 0;
    for (int tick = 0; tick < 4000; ++tick) {
        simulation.tick();
        const auto most = most_yields_for_one(simulation);
        if ((most == 1 && during_one++ % 160 == 0) || (most == 2 && during_two++ % 160 == 0))
            goes_on_after_a_floor_change(simulation);
    }
    CHECK(during_one > 0);
    CHECK(during_two > 0);
}

TEST_CASE("on the wait-for graph a mover that makes way at a floor change has its own place as its goal") {
    auto simulation = corridor(on_graph(reciprocal(true)), 1043.5f);
    while (simulation.fleet().movers[0].goal_source != GoalKind::making_way) {
        REQUIRE(simulation.ticks() < 2000);
        simulation.tick();
    }
    for (int tick = 0; tick < 20; ++tick)
        simulation.tick();
    REQUIRE(simulation.fleet().movers[0].goal_source == GoalKind::making_way);
    REQUIRE(simulation.fleet().movers[0].destination != simulation.fleet().movers[0].parking);
    const auto goal = simulation.fleet().movers[1].destination;
    auto changed = with_one_row_more(simulation);
    CHECK(changed.fleet().movers[0].destination == changed.fleet().movers[0].parking);
    CHECK(changed.fleet().movers[0].goal_source == GoalKind::automatic);
    std::istringstream in(stored(changed));
    auto again = Simulation::restored(in);
    for (int tick = 0; tick < 6000; ++tick) {
        changed.tick();
        again.tick();
    }
    CHECK(stored(again) == stored(changed));
    CHECK_FALSE(changed.fleet().movers[1].moving());
    CHECK(kinetra::distance(changed.fleet().movers[1].body.position, goal) < 1);
    CHECK(changed.motion().contact_ticks() == 0);
}

TEST_CASE("a mover deleted during a yield, whichever one it is, leaves the others their goals") {
    for (const auto &motion : {on_graph(plain_reciprocal(true)), test::with_planner_off()}) {
        CAPTURE(motion.path_planning);
        auto floor = load_blueprint(test::showcase_blueprint("corridor-passing"));
        floor.movers.insert(
            floor.movers.begin(),
            {"idle", Model::apm4220, Vec2{100, 1100} - mover_spec(Model::apm4220).dimension / 2});
        Simulation simulation(floor);
        simulation.set_workload(false);
        simulation.configure_motion(motion);
        REQUIRE(simulation.move_to(1, {1900, 700}));
        REQUIRE(simulation.move_to(2, {300, 700}));
        simulation.run();
        const auto &movers = simulation.fleet().movers;
        std::size_t changes = 0, yields = 0;
        while (movers[1].moving() || movers[2].moving()) {
            REQUIRE(simulation.ticks() < 8000);
            simulation.tick();
            if (yielding(simulation) == 0 || yields++ % 100 != 0)
                continue;
            for (std::size_t gone = 0; gone < movers.size(); ++gone) {
                CAPTURE(simulation.ticks());
                CAPTURE(gone);
                auto left = movers;
                left.erase(left.begin() + std::ptrdiff_t(gone));
                auto fewer = simulation.blueprint();
                fewer.movers.erase(fewer.movers.begin() + std::ptrdiff_t(gone));
                auto changed = changed_floor(simulation, std::move(fewer));
                ++changes;
                CHECK(yielding(changed) == 0);
                std::istringstream in(stored(changed));
                auto again = Simulation::restored(in);
                for (int tick = 0; tick < 6000; ++tick) {
                    changed.tick();
                    again.tick();
                }
                CHECK(stored(again) == stored(changed));
                CHECK(changed.motion().contact_ticks() == 0);
                REQUIRE(changed.fleet().movers.size() == left.size());
                for (std::size_t i = 0; i < left.size(); ++i) {
                    CHECK_FALSE(changed.fleet().movers[i].moving());
                    CHECK(kinetra::distance(changed.fleet().movers[i].body.position, left[i].destination) <
                          1);
                }
            }
        }
        CHECK(changes >= 9);
    }
}

TEST_CASE("a snapshot in the tick in which a yield has cleared goes on as the run does") {
    auto simulation = meeting_the_one_let_pass();
    std::size_t cleared = 0;
    for (int tick = 0; tick < 4000; ++tick) {
        simulation.tick();
        if (std::ranges::any_of(simulation.fleet().yields,
                                [](const auto &yield) { return yield && yield->cleared; })) {
            ++cleared;
            goes_on_after_a_snapshot(simulation);
        }
    }
    CHECK(cleared > 0);
}

TEST_CASE(
    "with path planning off a snapshot in the tick in which a yield has cleared goes on as the run does") {
    auto simulation = two_yield_to_one();
    std::size_t cleared = 0;
    for (int tick = 0; tick < 4000; ++tick) {
        simulation.tick();
        if (std::ranges::any_of(simulation.fleet().yields,
                                [](const auto &yield) { return yield && yield->cleared; })) {
            ++cleared;
            goes_on_after_a_snapshot(simulation);
        }
    }
    CHECK(cleared > 0);
}

TEST_CASE("a snapshot while movers rest from their remedies goes on as the run does") {
    auto simulation =
        on_two_lanes(1000, {{300, 100}, {900, 100}, {900, 300}, {500, 300}},
                     {{900, 100}, {100, 300}, {300, 100}, {500, 300}}, on_graph(plain_reciprocal(true)));
    std::size_t resting = 0;
    for (int tick = 0; tick < 6000 && resting < 4; ++tick) {
        simulation.tick();
        if (tick % 100 == 0 && rests(simulation)) {
            ++resting;
            goes_on_after_a_snapshot(simulation);
        }
    }
    CHECK(resting > 0);
}

TEST_CASE("with path planning off a snapshot while movers rest from their remedies goes on as the run does") {
    auto simulation = two_yield_to_one();
    std::size_t resting = 0;
    for (int tick = 0; tick < 6000 && resting < 4; ++tick) {
        simulation.tick();
        if (tick % 100 == 0 && rests(simulation)) {
            ++resting;
            goes_on_after_a_snapshot(simulation);
        }
    }
    CHECK(resting > 0);
}

TEST_CASE("one member of each cycle yields in the tick the cycle closes, and all reach their goal") {
    Blueprint floor;
    floor.name = "two lanes with a bay each";
    floor.dimension = {1400, 1000};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.zones = {{"northwest", {0, 200}, {600, 200}},
                   {"northeast", {1200, 200}, {200, 200}},
                   {"between", {0, 400}, {1400, 200}},
                   {"southwest", {0, 600}, {600, 200}},
                   {"southeast", {1200, 600}, {200, 200}}};
    const std::vector<Vec2> starts{{100, 100}, {1300, 100}, {100, 900}, {1300, 900}};
    for (std::size_t i = 0; i < starts.size(); ++i)
        floor.movers.push_back(
            {std::to_string(i), Model::apm4330, starts[i] - mover_spec(Model::apm4330).dimension / 2});
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(test::with_planner_off());
    for (const std::size_t i : {0U, 1U, 2U, 3U})
        REQUIRE(simulation.move_to(i, starts[i ^ 1U]));
    simulation.run();
    std::vector<std::uint64_t> closed(2), yielded(2);
    for (int tick = 0; tick < 6000; ++tick) {
        simulation.tick();
        for (const auto &cycle : simulation.wait_graph().cycles())
            if (auto &first = closed[cycle.front() / 2]; first == 0)
                first = simulation.ticks();
        for (const std::size_t lane : {0U, 1U}) {
            const bool west = simulation.fleet().yields_to_cycle(2 * lane),
                       east = simulation.fleet().yields_to_cycle(2 * lane + 1);
            REQUIRE_FALSE((west && east));
            if ((west || east) && yielded[lane] == 0)
                yielded[lane] = simulation.ticks();
        }
    }
    CHECK(closed[0] > 0);
    CHECK(closed[1] > 0);
    CHECK(yielded == closed);
    for (const std::size_t i : {0U, 1U, 2U, 3U})
        CHECK_FALSE(simulation.fleet().movers[i].moving());
    CHECK(simulation.motion().collisions() == 0);
}

namespace {
SealedPassage head_on_after_a_remedy(float width = 400) {
    SealedPassage scene(passage(width, {{900, 300}, {1100, 300}, {2100, 100}}), {2100, 300});
    scene.send(1, {100, 300});
    scene.wait_for_each_other(1);
    for (std::uint64_t tick = 0; tick < 4 * scene.retry() && !scene.yields(1); ++tick)
        scene.wait_for_each_other(1);
    REQUIRE(scene.yields(1));
    REQUIRE_FALSE(scene.yields(0));
    return scene;
}

bool yields_within(SealedPassage &scene, std::size_t mover, std::uint64_t ticks) {
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        scene.wait_for(std::nullopt, 1);
        if (scene.yields(mover))
            return true;
    }
    return false;
}

bool yields_along(const std::vector<kinetra::DirectedEdge> &waits, SealedPassage &scene, std::size_t mover,
                  std::uint64_t ticks) {
    for (std::uint64_t tick = 0; tick < ticks && !scene.yields(mover); ++tick)
        scene.wait_along(waits, 1);
    return scene.yields(mover);
}

void let_the_remedy_fail(SealedPassage &scene) {
    for (std::uint64_t tick = 0; scene.yields(1); ++tick) {
        REQUIRE(tick < 4 * scene.retry());
        scene.wait_for(std::nullopt, 1);
    }
}
}

TEST_CASE("in a cycle of movers driving by plans one yields at once, and the other keeps its route") {
    for (const bool by_plans : {false, true}) {
        CAPTURE(by_plans);
        SealedPassage scene(passage(600, {{900, 300}, {1100, 300}, {2100, 100}}), {2100, 300}, by_plans);
        scene.send(1, {100, 300});
        const auto route = [&scene] {
            const auto places = scene.mover(0).route.route();
            return std::vector<Vec2>(places.begin(), places.end());
        };
        const auto before = route();
        scene.wait_for_each_other(1);
        CHECK(scene.yields(1) == by_plans);
        CHECK((route() == before) == by_plans);
        CHECK(scene.remedies(0) == 1);
        if (!by_plans)
            continue;
        REQUIRE(scene.yields(1));
        scene.place(1, scene.refuge(1));
        scene.steer();
        REQUIRE(scene.yields_still(1));
        scene.wait_for(std::nullopt, 2);
        CHECK(route() == before);
        CHECK(scene.remedies(0) == 1);
    }
}

TEST_CASE("after a remedy that failed the holder is asked next, as long as it stands where it stood") {
    auto scene = head_on_after_a_remedy();
    let_the_remedy_fail(scene);
    CHECK(yields_within(scene, 0, 4 * scene.retry()));
}

TEST_CASE("after a remedy that failed nobody is asked once the holder or the mover itself has moved on") {
    for (const std::size_t moved_on : {0U, 1U})
        for (const bool waits_again : {false, true}) {
            CAPTURE(moved_on);
            CAPTURE(waits_again);
            auto scene = head_on_after_a_remedy();
            let_the_remedy_fail(scene);
            scene.place(moved_on,
                        scene.mover(moved_on).body.position + Vec2{moved_on == 0 ? -50.f : 50.f, 0});
            if (waits_again)
                scene.wait_for(2, 1);
            CHECK_FALSE(yields_within(scene, 0, 8 * scene.retry()));
        }
}

TEST_CASE("after a remedy that failed nobody is asked while the holder or the mover itself drives") {
    for (const std::size_t driving : {0U, 1U}) {
        CAPTURE(driving);
        auto scene = head_on_after_a_remedy();
        let_the_remedy_fail(scene);
        scene.drive(driving, 1.5f);
        CHECK_FALSE(yields_within(scene, 0, 8 * scene.retry()));
        CHECK_FALSE(scene.yields(1));
        scene.drive(driving, 0.5f);
        CHECK(yields_within(scene, 0, 4 * scene.retry()));
    }
}

namespace {
SealedPassage another_meets_the_one_let_pass(bool arrived) {
    auto scene = head_on_after_a_remedy(200);
    scene.place(1, arrived ? scene.refuge(1) : Vec2{1100, 250});
    if (!arrived)
        scene.drive(1, 2);
    scene.steer();
    REQUIRE(scene.yields_still(1) == arrived);
    scene.place(2, {1500, 300});
    scene.send(2, {100, 300});
    return scene;
}
}

TEST_CASE("a second mover yields at once when it meets the one that is let pass, also after a snapshot") {
    for (const bool arrived : {false, true}) {
        CAPTURE(arrived);
        std::vector<std::string> states;
        for (const bool restored : {false, true}) {
            auto scene = another_meets_the_one_let_pass(arrived);
            REQUIRE(yields_along({{0, 2}, {2, 0}}, scene, 2, 1));
            CHECK(scene.yields(1));
            CHECK_FALSE(scene.yields(0));
            if (restored)
                scene.store_and_restore();
            for (std::uint64_t tick = 0; tick < 6 * scene.retry(); ++tick) {
                scene.wait_for(std::nullopt, 1);
                scene.steer();
            }
            states.push_back(scene.stored());
        }
        CHECK(states[0] == states[1]);
    }
}

TEST_CASE("in one cycle with a mover on its way aside nobody else is asked, and somebody is once it stands") {
    const std::vector<kinetra::DirectedEdge> waits{{0, 2}, {0, 1}, {1, 0}, {2, 0}};
    auto on_its_way = another_meets_the_one_let_pass(false);
    on_its_way.wait_for(std::nullopt, on_its_way.retry());
    CHECK_FALSE(yields_along(waits, on_its_way, 2, on_its_way.retry() - 1));
    CHECK(on_its_way.yields(1));
    auto standing = another_meets_the_one_let_pass(true);
    standing.wait_for(std::nullopt, standing.retry());
    CHECK(yields_along(waits, standing, 2, 1));
    CHECK(standing.yields(1));
}

TEST_CASE("while only the mover that stands aside holds the one it lets pass, nothing new is tried") {
    auto scene = head_on_after_a_remedy(200);
    const Vec2 refuge = scene.refuge(1);
    scene.place(1, refuge);
    scene.steer();
    scene.wait_for(std::nullopt, 2 * scene.retry());
    scene.progress(0).best_remaining = 1;
    for (std::uint64_t tick = 0; tick < 3 * scene.retry(); ++tick) {
        scene.place(1, refuge - Vec2{0, (tick / 10) % 2 == 0 ? 15.f : 0.f});
        scene.wait_for_each_other(1);
        REQUIRE(scene.yields_still(1));
        REQUIRE_FALSE(scene.yields(0));
        REQUIRE(scene.progress(0).best_remaining == 1);
    }
}

TEST_CASE("a mover let pass by a second is let pass by another once the first yield has ended") {
    auto scene = another_meets_the_one_let_pass(true);
    REQUIRE(yields_along({{0, 2}, {2, 0}}, scene, 2, 1));
    scene.place(2, scene.refuge(2));
    scene.steer();
    scene.send(1, {100, 300});
    REQUIRE_FALSE(scene.yields(1));
    scene.place(1, {1100, 300});
    scene.wait_for(std::nullopt, scene.retry());
    REQUIRE(scene.yields(2));
    CHECK(yields_along({{0, 1}, {1, 0}}, scene, 1, scene.retry()));
    CHECK(scene.yields(2));
    CHECK(scene.trips() == 2);
}

TEST_CASE("a second yield that a new goal ended leaves nothing behind when the mover yields again") {
    auto scene = another_meets_the_one_let_pass(true);
    REQUIRE(yields_along({{0, 2}, {2, 0}}, scene, 2, 1));
    scene.place(2, scene.refuge(2));
    scene.steer();
    scene.send(1, {100, 300});
    scene.place(1, {500, 300});
    scene.wait_for(std::nullopt, scene.retry());
    REQUIRE(scene.trips() == 1);
    scene.send(2, {100, 300});
    scene.place(2, {1500, 300});
    REQUIRE_FALSE(scene.yields(2));
    REQUIRE(yields_along({{0, 2}, {2, 0}}, scene, 2, 1));
    CHECK(scene.trips() == 1);
}

TEST_CASE("switching the wait-for graph off forgets the first and the second yield") {
    auto scene = another_meets_the_one_let_pass(true);
    REQUIRE(yields_along({{0, 2}, {2, 0}}, scene, 2, 1));
    REQUIRE(scene.trips() == 2);
    scene.switch_off();
    CHECK_FALSE(scene.yields(1));
    CHECK_FALSE(scene.yields(2));
    CHECK(scene.trips() == 0);
}

TEST_CASE("a seal whose remedies keep failing is left alone longer and longer") {
    const Vec2 in_the_lane{1100, 300};
    SealedPassage scene(passage(200, {{900, 300}, {1900, 100}, {2100, 100}}), {2100, 300});
    scene.stage(1, in_the_lane);
    std::vector<std::uint64_t> begun;
    for (std::uint64_t tick = 0; tick < 12000; ++tick) {
        scene.wait_for(1, 1);
        if (!scene.makes_way(1))
            continue;
        begun.push_back(tick);
        scene.arrive(1);
        scene.stage(1, in_the_lane);
    }
    REQUIRE(begun.size() > 4);
    CHECK(begun.size() < 14);
    CHECK(begun.back() - begun[begun.size() - 2] > 10 * 200);
}

TEST_CASE("a mover that stands at its refuge stays there while the other has yet to pass") {
    auto scene = head_on_after_a_remedy(200);
    REQUIRE(scene.refuge(1) == Vec2{1100, 100});
    scene.place(1, scene.refuge(1));
    for (std::uint64_t tick = 0; tick < 3 * scene.retry(); ++tick) {
        scene.wait_for(std::nullopt, 1);
        scene.steer();
        REQUIRE(scene.yields_still(1));
        REQUIRE_FALSE(scene.yields(0));
    }
}

TEST_CASE("remedies that keep failing leave the movers alone longer and longer, also while they shuffle") {
    for (const float shuffle : {0.f, 12.f}) {
        CAPTURE(shuffle);
        SealedPassage scene(passage(200, {{900, 300}, {1100, 300}}), {2100, 300});
        scene.send(1, {100, 300});
        const std::vector<Vec2> places{scene.mover(0).body.position, scene.mover(1).body.position};
        std::vector<std::uint64_t> begun;
        for (std::uint64_t tick = 0; tick < 12000; ++tick) {
            const bool before = scene.yields(0) || scene.yields(1);
            for (const std::size_t i : {0U, 1U})
                scene.place(i, places[i] + Vec2{(tick / 40) % 2 == 0 ? 0.f : shuffle, 0});
            scene.wait_for_each_other(1);
            if (!before && (scene.yields(0) || scene.yields(1)))
                begun.push_back(tick);
        }
        REQUIRE(begun.size() > 4);
        CHECK(begun.size() < 14);
        CHECK(begun.back() - begun[begun.size() - 2] > 10 * 200);
    }
}

TEST_CASE("a yield is one remedy for each of the two, also once the mover that yields stands aside") {
    auto scene = head_on_after_a_remedy(200);
    scene.place(1, scene.refuge(1));
    scene.steer();
    scene.wait_for_each_other(3);
    REQUIRE(scene.yields_still(1));
    CHECK(scene.remedies(0) == 1);
    CHECK(scene.remedies(1) == 1);
}

namespace {
constexpr Vec2 mouth_of_the_corridor{1300, 500}, end_of_the_corridor{1300, 1900};
constexpr float far_side = 3300;

SealedPassage search_of_the_floor(Vec2 goal) {
    Blueprint floor;
    floor.name = "a lane into a room, with a long corridor aside";
    floor.dimension = {3400, 2000};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.zones = {{"above the lane", {0, 0}, {1600, 200}},
                   {"before the corridor", {0, 400}, {1200, 1600}},
                   {"past the corridor", {1400, 400}, {200, 1600}}};
    std::vector<Vec2> centers{{900, 300}, {1100, 300}, {far_side, mouth_of_the_corridor.y}};
    for (float y = mouth_of_the_corridor.y + 200; y < end_of_the_corridor.y; y += 200)
        centers.push_back({end_of_the_corridor.x, y});
    for (std::size_t i = 0; i < centers.size(); ++i)
        floor.movers.push_back(
            {std::to_string(i), Model::apm4220, centers[i] - mover_spec(Model::apm4220).dimension / 2});
    SealedPassage scene(floor, goal);
    scene.send(1, {100, 300});
    scene.send(2, mouth_of_the_corridor);
    for (std::size_t i = 3; i < centers.size(); ++i)
        scene.place(i, {far_side, centers[i].y});
    return scene;
}
}

TEST_CASE("a search of the floor that stops goes on in the next round, also after a snapshot") {
    for (const bool restored : {false, true}) {
        CAPTURE(restored);
        auto scene = search_of_the_floor({1500, 300});
        scene.wait_for_each_other(1 + 3 * scene.retry());
        CHECK_FALSE(scene.yields(1));
        if (restored)
            scene.store_and_restore();
        scene.wait_for_each_other(scene.retry() - 1);
        CHECK_FALSE(scene.yields(1));
        REQUIRE(yields_along({{0, 1}, {1, 0}}, scene, 1, 1));
        CHECK(scene.refuge(1) == end_of_the_corridor);
    }
}

TEST_CASE("a search of the floor starts anew for another mover, and finds what has come free near it") {
    auto scene = search_of_the_floor({1500, 300});
    scene.wait_for_each_other(1 + 3 * scene.retry());
    REQUIRE_FALSE(scene.yields(1));
    scene.send(2, {far_side, mouth_of_the_corridor.y});
    scene.place(1, {far_side, 1900});
    scene.place(3, {1100, 300});
    scene.send(3, {100, 300});
    REQUIRE(yields_along({{0, 3}, {3, 0}}, scene, 3, 2 * scene.retry()));
    CHECK(scene.refuge(3) == mouth_of_the_corridor);
}

TEST_CASE("a search of the floor that ends in an even round without a place aside takes any place") {
    auto scene = search_of_the_floor({1500, 300});
    scene.send(4, end_of_the_corridor);
    scene.place(5, {700, 300});
    scene.wait_for_each_other(1 + 3 * scene.retry());
    REQUIRE_FALSE(scene.yields(1));
    REQUIRE(yields_along({{0, 1}, {1, 0}}, scene, 1, 8 * scene.retry()));
    CHECK(scene.refuge(1) == Vec2{1200, 300});
}

TEST_CASE("a search for any place goes on in the next round too, past places that no way leads to") {
    for (const bool restored : {false, true}) {
        CAPTURE(restored);
        auto scene = search_of_the_floor({1100, 300});
        scene.place(3, {1500, 300});
        scene.send(4, {1300, 300});
        for (int round = 0; round < 8 && !scene.yields(1); ++round) {
            if (restored)
                scene.store_and_restore();
            yields_along({{0, 1}, {1, 0}}, scene, 1, scene.retry());
        }
        REQUIRE(scene.yields(1));
        CHECK(scene.refuge(1) == end_of_the_corridor);
    }
}

TEST_CASE("a search of the floor that found nothing starts again, and finds a place once the way is free") {
    auto scene = search_of_the_floor({1500, 300});
    scene.place(3, {1300, 300});
    scene.place(4, {700, 300});
    for (std::uint64_t tick = 0; tick < 16 * scene.retry(); ++tick) {
        scene.wait_for_each_other(1);
        REQUIRE_FALSE((scene.yields(0) || scene.yields(1)));
    }
    scene.place(3, {far_side, 700});
    CHECK(yields_along({{0, 1}, {1, 0}}, scene, 1, 16 * scene.retry()));
}

TEST_CASE("a mover that stands on the goal of the one it lets pass goes to any place in the next odd round") {
    auto scene = search_of_the_floor({1100, 300});
    scene.wait_for_each_other(3 * scene.retry());
    CHECK_FALSE(scene.yields(1));
    scene.wait_for_each_other(1);
    REQUIRE(scene.yields(1));
    CHECK(scene.refuge(1) == Vec2{1300, 300});
}

namespace {
constexpr Vec2 shut_pocket{1100, 100}, open_bay{1500, 700}, left_place{975, 300}, right_place{1225, 300};

SealedPassage pocket_behind(const std::vector<Vec2> &places, const std::vector<Vec2> &closed) {
    Blueprint floor;
    floor.name = "a lane with a pocket behind two processing places, and a bay on its other side";
    floor.dimension = {2200, 800};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.zones = {
        {"before the pocket", {0, 0}, {800, 400}},      {"left of the pocket", {800, 0}, {200, 200}},
        {"right of the pocket", {1200, 0}, {200, 200}}, {"past the pocket", {1400, 0}, {800, 400}},
        {"before the bay", {0, 600}, {1400, 200}},      {"past the bay", {1600, 600}, {600, 200}}};
    for (const Vec2 center : closed)
        floor.zones.push_back({"closed", center - floor.cell_size / 2, floor.cell_size});
    const Vec2 widest{floor.mover_max_extent, floor.mover_max_extent};
    for (const Vec2 place : places)
        floor.producers.push_back({"producer", Model::kuka, {100, 100}, place - widest / 2});
    const std::vector<Vec2> centers{{900, 500}, {1100, 500}, {300, 500}, {500, 500}};
    for (std::size_t i = 0; i < centers.size(); ++i)
        floor.movers.push_back(
            {std::to_string(i), Model::apm4220, centers[i] - mover_spec(Model::apm4220).dimension / 2});
    SealedPassage scene(floor, {2100, 500});
    scene.send(1, {100, 500});
    return scene;
}

}

TEST_CASE(
    "a mover makes way into no pocket that movers sent to the stations before it afterwards would shut") {
    auto scene = pocket_behind({left_place, right_place}, {});
    REQUIRE(yields_along({{0, 1}, {1, 0}}, scene, 1, 2 * scene.retry()));
    CHECK(scene.refuge(1) == open_bay);
    scene.send(2, left_place);
    scene.send(3, right_place);
    scene.place(2, left_place);
    scene.place(3, right_place);
    scene.wait_along({{0, 1}, {1, 0}}, 1);
    REQUIRE(scene.yields(1));
    CHECK(scene.refuge(1) == open_bay);
}

TEST_CASE("a pocket behind two processing places is taken in the third round when there is no other refuge") {
    auto scene = pocket_behind({left_place, right_place}, {open_bay});
    scene.wait_for_each_other(2 * scene.retry());
    CHECK_FALSE(scene.yields(1));
    scene.wait_for_each_other(1);
    REQUIRE(scene.yields(1));
    CHECK(scene.refuge(1) == shut_pocket);
}

TEST_CASE(
    "a pocket behind the mover's own processing place is a refuge at once, behind another's it is not") {
    for (const bool own : {true, false}) {
        CAPTURE(own);
        auto scene = pocket_behind({left_place}, {open_bay, {1300, 300}});
        if (own)
            scene.send(1, left_place);
        CHECK(yields_along({{0, 1}, {1, 0}}, scene, 1, 2 * scene.retry()) == own);
        if (own)
            CHECK(scene.refuge(1) == shut_pocket);
    }
}

TEST_CASE("a remedy that fails puts none of the timers of the last resort back") {
    auto scene = head_on_after_a_remedy();
    scene.progress(1).no_progress = 700;
    scene.progress(1).route_recovery_attempts = 3;
    scene.progress(1).best_remaining = 10;
    let_the_remedy_fail(scene);
    CHECK(scene.progress(1).no_progress == 700);
    CHECK(scene.progress(1).route_recovery_attempts == 3);
    CHECK(scene.progress(1).best_remaining == 10);
}

namespace {
struct Parting {
    double seconds{};
    std::uint64_t contacts{};
    std::uint64_t route_recoveries{};
};

struct Trip {
    Vec2 start, goal;
};

Parting time_to_part(Blueprint floor, const std::vector<Trip> &trips, const MotionSettings &motion,
                     double limit) {
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    for (std::size_t i = 0; i < trips.size(); ++i)
        floor.movers.push_back(
            {std::to_string(i), Model::apm4330, trips[i].start - mover_spec(Model::apm4330).dimension / 2});
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(motion);
    for (std::size_t i = 0; i < trips.size(); ++i)
        REQUIRE(simulation.move_to(i, trips[i].goal));
    simulation.run();
    const auto &movers = simulation.fleet().movers;
    while (std::ranges::any_of(movers, &Mover::moving) && simulation.time() < limit)
        simulation.tick();
    return {simulation.time(), simulation.motion().collisions(), simulation.fleet().timers.route_recoveries};
}

Parting head_on(int cells_to_the_bay, bool mirrored, const MotionSettings &motion, double limit) {
    const float bay = 2000 + 200.f * float(cells_to_the_bay), end = std::max(4200.f, bay + 400);
    const auto placed = [&](Vec2 position, float width) {
        return mirrored ? Vec2{end - position.x - width, position.y} : position;
    };
    Blueprint floor;
    floor.name = "a lane of one cell with its only bay behind the pair";
    floor.dimension = {end, 600};
    floor.zones = {{"north", {0, 0}, {end, 200}},
                   {"before the bay", placed({0, 400}, bay), {bay, 200}},
                   {"past the bay", placed({bay + 200, 400}, end - bay - 200), {end - bay - 200, 200}}};
    return time_to_part(floor,
                        {{placed({300, 300}, 0), placed({end - 100, 300}, 0)},
                         {placed({3700, 300}, 0), placed({100, 300}, 0)}},
                        motion, limit);
}

Parting ring_of_three(int cells_to_the_bay, std::size_t late, float behind, const MotionSettings &motion,
                      double limit) {
    const float middle = 1600, bay = middle - 200.f * float(cells_to_the_bay), end = 2 * middle + 200;
    Blueprint floor;
    floor.name = "three lanes that meet, with one bay";
    floor.dimension = {end, middle + 400};
    floor.zones = {{"northwest", {0, 0}, {middle, middle}},
                   {"northeast", {middle + 200, 0}, {middle, middle}},
                   {"before the bay", {0, middle + 200}, {bay, 200}},
                   {"past the bay", {bay + 200, middle + 200}, {end - bay - 200, 200}}};
    const float lane = middle + 100;
    std::vector<Trip> trips{{{lane - 1000, lane}, {lane, 100}},
                            {{lane, lane - 1000}, {end - 100, lane}},
                            {{lane + 1000, lane}, {100, lane}}};
    const std::vector<Vec2> back{{-behind, 0}, {0, -behind}, {behind, 0}};
    trips[late].start = trips[late].start + back[late];
    return time_to_part(floor, trips, motion, limit);
}
}

TEST_CASE("the wait-for graph parts a head-on pair no later than the policies, however far the bay lies") {
    std::uint64_t recoveries = 0;
    for (const bool mirrored : {false, true})
        for (const int cells : {1, 2, 3, 5, 8, 13}) {
            CAPTURE(mirrored);
            CAPTURE(cells);
            const auto graph = head_on(cells, mirrored, on_graph(every_policy(plain_reciprocal(true))), 60);
            const auto policies = head_on(cells, mirrored, every_policy(plain_reciprocal(true)), 60);
            CHECK(graph.seconds < 60);
            CHECK(graph.seconds <= policies.seconds);
            CHECK(graph.contacts == 0);
            recoveries += policies.route_recoveries;
        }
    CHECK_MESSAGE(recoveries > 0, "The policies never planned a route again");
}

TEST_CASE("the wait-for graph parts every ring of three, over seven starts no later than the policies") {
    std::uint64_t recoveries = 0;
    for (const int cells : {0, 1, 3, 6}) {
        CAPTURE(cells);
        double on_the_graph = 0, by_policies = 0;
        for (const auto &[late, behind] : std::vector<std::pair<std::size_t, float>>{
                 {0, 0.f}, {0, 60.f}, {0, 120.f}, {1, 60.f}, {1, 120.f}, {2, 60.f}, {2, 120.f}}) {
            CAPTURE(late);
            CAPTURE(behind);
            const auto graph =
                ring_of_three(cells, late, behind, on_graph(every_policy(plain_reciprocal(true))), 60);
            CHECK(graph.seconds < 60);
            CHECK(graph.contacts == 0);
            on_the_graph += graph.seconds;
            const auto policies =
                ring_of_three(cells, late, behind, every_policy(plain_reciprocal(true)), 60);
            by_policies += policies.seconds;
            recoveries += policies.route_recoveries;
        }
        CHECK(on_the_graph <= by_policies);
    }
    CHECK_MESSAGE(recoveries > 0, "The policies never planned a route again");
}

namespace {
Simulation corridor_from_north_to_south() {
    auto floor = load_blueprint(test::showcase_blueprint("corridor-passing"));
    const auto turn = [](Vec2 &place) { std::swap(place.x, place.y); };
    turn(floor.dimension);
    for (auto &mover : floor.movers)
        turn(mover.position);
    for (auto &zone : floor.zones) {
        turn(zone.position);
        turn(zone.dimension);
    }
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(test::with_planner_off());
    REQUIRE(simulation.move_to(0, {700, 1900}));
    REQUIRE(simulation.move_to(1, {700, 300}));
    simulation.run();
    return simulation;
}

bool wall_before_goal(const Simulation &simulation, std::size_t mover) {
    const auto &m = simulation.fleet().movers[mover];
    return !simulation.floor_plan().grid().clear(m.body.position, m.destination, m.body.half_extents,
                                                 kinetra::RouteTies::travel);
}
}

TEST_CASE("with path planning off the mover let pass drives straight, in a corridor along x and along y") {
    for (const bool turned : {false, true}) {
        CAPTURE(turned);
        auto simulation = turned ? corridor_from_north_to_south() : corridor(test::with_planner_off());
        const std::vector<Vec2> goals{simulation.fleet().movers[0].destination,
                                      simulation.fleet().movers[1].destination};
        drive_until_yielding(simulation);
        const std::size_t passes = simulation.fleet().yields_to_cycle(0) ? 1 : 0;
        for (int tick = 0; tick < 8000; ++tick) {
            simulation.tick();
            REQUIRE_FALSE(simulation.fleet().yields_to_cycle(passes));
            REQUIRE(simulation.fleet().movers[passes].route.route().size() <= 1);
        }
        for (const std::size_t i : {0U, 1U})
            CHECK(stands_on(simulation.fleet().movers[i], goals[i]));
        CHECK(simulation.motion().collisions() == 0);
    }
}

namespace {
bool straight_way_hits(const Simulation &simulation, std::size_t mover, std::size_t other) {
    const auto &m = simulation.fleet().movers[mover];
    return kinetra::swept_box_overlaps(m.body.position, m.destination, m.body.half_extents,
                                       simulation.fleet().movers[other].body);
}

bool blocked_by_a_mover(const Simulation &simulation, std::size_t mover) {
    const auto &movers = simulation.fleet().movers;
    const auto &m = movers[mover];
    const float cell = simulation.floor_plan().cell_size().x;
    const Vec2 ahead = m.body.position + kinetra::limited(m.destination - m.body.position, cell);
    const Vec2 extent = m.body.half_extents + simulation.floor_plan().clearance();
    for (std::size_t other = 0; other < movers.size(); ++other)
        if (other != mover && kinetra::swept_box_overlaps(m.body.position, ahead, extent, movers[other].body))
            return true;
    return !simulation.wait_graph().holders(mover).empty();
}
}

TEST_CASE("with path planning off a mover keeps its straight way until the parked one blocks it") {
    Blueprint floor;
    floor.name = "an open floor";
    floor.dimension = {2200, 1000};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    const Vec2 from{300, 500}, parked{1100, 500}, goal{1900, 500};
    floor.movers = {{"drives", Model::apm4220, from - half}, {"parked", Model::apm4220, parked - half}};
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(test::with_planner_off());
    REQUIRE(simulation.move_to(0, goal));
    simulation.run();
    constexpr std::uint64_t home_by = 1343;
    std::optional<std::uint64_t> home_at;
    bool kept_its_place = true, goes_round = false;
    for (int tick = 0; tick < 8000; ++tick) {
        simulation.tick();
        if (!goes_round && simulation.fleet().movers[0].route.route().size() > 1) {
            goes_round = true;
            CHECK(blocked_by_a_mover(simulation, 0));
        }
        kept_its_place = kept_its_place && stands_on(simulation.fleet().movers[1], parked);
        if (!home_at && stands_on(simulation.fleet().movers[0], goal))
            home_at = simulation.ticks();
    }
    CHECK(goes_round);
    CHECK(home_at.value_or(simulation.ticks()) <= home_by);
    CHECK(kept_its_place);
    CHECK(stands_on(simulation.fleet().movers[0], goal));
    CHECK(stands_on(simulation.fleet().movers[1], parked));
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("with path planning off a parked mover leaves the corridor round the corner and comes home") {
    for (const float parked : {643.5f, 1043.5f, 1343.5f}) {
        CAPTURE(parked);
        auto simulation = corridor(test::with_planner_off(), parked);
        const Vec2 home = simulation.fleet().movers[0].parking;
        const Vec2 goal = simulation.fleet().movers[1].destination;
        bool made_way = false;
        for (int tick = 0; tick < 5000; ++tick) {
            simulation.tick();
            made_way = made_way || simulation.fleet().movers[0].goal_source == GoalKind::making_way;
        }
        CHECK(made_way);
        CHECK(stands_on(simulation.fleet().movers[1], goal));
        CHECK(stands_on(simulation.fleet().movers[0], home));
        CHECK(simulation.motion().collisions() == 0);
    }
}

TEST_CASE("with path planning off a snapshot during a yield and on the way back goes on as the run does") {
    auto simulation = corridor(test::with_planner_off());
    std::size_t aside = 0, back = 0;
    for (int tick = 0; tick < 6000; ++tick) {
        simulation.tick();
        const bool yields = yielding(simulation) > 0;
        const auto &movers = simulation.fleet().movers;
        const bool returns = !yields && std::ranges::any_of(movers, [](const Mover &mover) {
            return mover.route.route().size() > 1;
        });
        if ((yields && aside++ % 100 == 0) || (returns && back++ % 100 == 0))
            goes_on_after_a_snapshot(simulation);
    }
    CHECK(aside > 0);
    CHECK(back > 0);
}

TEST_CASE("switching the wait-for graph off gives a yielding mover a way round the corner to its goal") {
    auto simulation = corridor(test::with_planner_off());
    drive_until_yielding(simulation);
    const std::size_t yielder = simulation.fleet().yields_to_cycle(0) ? 0 : 1;
    const Vec2 goal = simulation.fleet().movers[yielder].destination;
    while (!wall_before_goal(simulation, yielder)) {
        REQUIRE(simulation.fleet().yields_to_cycle(yielder));
        simulation.tick();
    }
    REQUIRE(simulation.fleet().yields_to_cycle(yielder));
    auto motion = test::with_planner_off();
    motion.planning.wait_for_graph = motion.planning.demand_parking = false;
    simulation.configure_motion(motion);
    CHECK(yielding(simulation) == 0);
    CHECK(simulation.fleet().movers[yielder].destination == goal);
    CHECK(simulation.fleet().movers[yielder].route.route().size() > 1);
}

namespace {
struct WayBack {
    Simulation simulation;
    std::size_t mover{};
};

WayBack a_shuttle_on_its_way_back_round_the_corner(bool path_planning) {
    auto floor = load_blueprint(test::showcase_blueprint("corridor-passing"));
    floor.movers[0].position.x += 125;
    floor.movers[1].position.x += 60;
    Simulation simulation(floor);
    simulation.set_workload(false);
    auto motion = test::with_planner_off();
    motion.path_planning = path_planning;
    simulation.configure_motion(motion);
    REQUIRE(simulation.shuttle(0, {1900, 700}));
    REQUIRE(simulation.shuttle(1, {300, 700}));
    simulation.run();
    std::vector<std::size_t> turns(2);
    while (true) {
        REQUIRE(simulation.ticks() < 8000);
        const auto before = simulation.fleet();
        simulation.tick();
        for (const std::size_t i : {0U, 1U}) {
            turns[i] += simulation.fleet().movers[i].destination == before.movers[i].destination ? 0U : 1U;
            if (turns[i] > 0 && before.yields_to_cycle(i) && !simulation.fleet().yields_to_cycle(i) &&
                wall_before_goal(simulation, i)) {
                REQUIRE(simulation.fleet().movers[i].route.route().size() > 1);
                return {simulation, i};
            }
        }
    }
}

bool arrives(Simulation &simulation, std::size_t mover, Vec2 goal) {
    for (int tick = 0; tick < 6000; ++tick) {
        simulation.tick();
        if (kinetra::distance(simulation.fleet().movers[mover].body.position, goal) < 1)
            return true;
    }
    return false;
}
}

TEST_CASE("a floor change elsewhere leaves a mover on its way back round the corner, planning on or off") {
    for (const bool path_planning : {true, false}) {
        CAPTURE(path_planning);
        const auto scene = a_shuttle_on_its_way_back_round_the_corner(path_planning);
        const Vec2 goal = scene.simulation.fleet().movers[scene.mover].destination;
        auto unchanged = scene.simulation;
        REQUIRE(arrives(unchanged, scene.mover, goal));
        auto changed = with_one_row_more(scene.simulation);
        REQUIRE(changed.fleet().movers[scene.mover].destination == goal);
        CHECK(arrives(changed, scene.mover, goal));
    }
}

namespace {
std::size_t corners_ahead(const Simulation &simulation, std::size_t mover) {
    return simulation.fleet().movers[mover].route.route().size() - 1;
}
}

TEST_CASE("with path planning off a mover that stepped aside goes round corners until it arrives") {
    const auto [simulation, mover] = a_shuttle_on_its_way_back_round_the_corner(false);
    const Vec2 goal = simulation.fleet().movers[mover].destination, elsewhere{goal.x, 900};
    for (const Vec2 place : {goal, elsewhere}) {
        CAPTURE(place.y);
        auto sent = simulation;
        const Vec2 before = sent.fleet().movers[mover].body.position;
        REQUIRE(sent.move_to(mover, place));
        REQUIRE(wall_before_goal(sent, mover));
        CHECK(corners_ahead(sent, mover) > 0);
        while (sent.fleet().movers[mover].moving()) {
            REQUIRE(sent.ticks() < 16000);
            sent.tick();
        }
        REQUIRE(stands_on(sent.fleet().movers[mover], place));
        REQUIRE(sent.move_to(mover, before));
        REQUIRE(wall_before_goal(sent, mover));
        CHECK(corners_ahead(sent, mover) == 0);
    }
}

TEST_CASE("with path planning off a mover on its way back keeps its corners whenever its route is planned") {
    const auto [simulation, mover] = a_shuttle_on_its_way_back_round_the_corner(false);
    const Vec2 goal = simulation.fleet().movers[mover].destination;
    const auto goes_back_round = [mover = mover, goal](Simulation run) {
        CHECK(run.fleet().movers[mover].destination == goal);
        CHECK(corners_ahead(run, mover) > 0);
        CHECK(arrives(run, mover, goal));
        CHECK(run.motion().collisions() == 0);
    };
    SUBCASE("another setting plans every route again") {
        auto run = simulation;
        auto motion = run.motion_settings();
        motion.heatmap = true;
        run.configure_motion(motion);
        goes_back_round(run);
    }
    SUBCASE("sent again to the goal it has") {
        auto run = simulation;
        REQUIRE(run.move_to(mover, goal));
        goes_back_round(run);
    }
    SUBCASE("the floor changes twice") {
        goes_back_round(with_one_row_more(with_one_row_more(simulation)));
    }
    SUBCASE("a stored run is opened, and then its floor changes") {
        const auto text = stored(simulation);
        std::istringstream in(text);
        const auto again = Simulation::restored(in);
        REQUIRE(stored(again) == text);
        const auto changed = with_one_row_more(again);
        CHECK(stored(changed) == stored(with_one_row_more(simulation)));
        goes_back_round(changed);
    }
}

TEST_CASE("with path planning off a mover on its way back comes home round the corner though FORCE fell") {
    const auto [simulation, mover] = a_shuttle_on_its_way_back_round_the_corner(false);
    const Vec2 goal = simulation.fleet().movers[mover].destination;
    for (const double force : {1., 1e-40}) {
        CAPTURE(force);
        auto run = simulation;
        auto motion = run.motion_settings();
        motion.acceleration_limit = force;
        REQUIRE_NOTHROW(run.configure_motion(motion));
        for (int tick = 0; tick < 50; ++tick)
            REQUIRE_NOTHROW(run.tick());
        std::istringstream in(stored(run));
        auto again = Simulation::restored(in);
        for (int tick = 0; tick < 50; ++tick) {
            REQUIRE_NOTHROW(run.tick());
            REQUIRE_NOTHROW(again.tick());
        }
        CHECK(stored(again) == stored(run));
        CHECK(run.fleet().movers[mover].destination == goal);
        REQUIRE(wall_before_goal(run, mover));
        run.configure_motion(simulation.motion_settings());
        REQUIRE(run.move_to(1 - mover, {300, 300}));
        REQUIRE(run.move_to(mover, goal));
        CHECK(corners_ahead(run, mover) > 0);
        CHECK(arrives(run, mover, goal));
    }
}

TEST_CASE("path planning switched off under way leaves corners to a mover on its way back alone") {
    auto planned = a_shuttle_on_its_way_back_round_the_corner(true);
    auto &back = planned.simulation;
    const Vec2 goal = back.fleet().movers[planned.mover].destination;
    back.configure_motion(test::with_planner_off());
    CHECK(corners_ahead(back, planned.mover) > 0);
    CHECK(arrives(back, planned.mover, goal));

    auto motion = test::with_planner_off();
    motion.path_planning = true;
    auto simulation = corridor(motion, 1043.5f);
    REQUIRE(simulation.move_to(1, {300, 900}));
    REQUIRE(wall_before_goal(simulation, 1));
    REQUIRE(corners_ahead(simulation, 1) > 0);
    simulation.configure_motion(test::with_planner_off());
    CHECK(corners_ahead(simulation, 1) == 0);
}

TEST_CASE("with path planning off a floor change sends a mover back round the corner from its refuge") {
    SUBCASE("one that yielded to a cycle") {
        auto simulation = corridor(test::with_planner_off());
        drive_until_yielding(simulation);
        const std::size_t yielder = simulation.fleet().yields_to_cycle(0) ? 0 : 1;
        const Vec2 goal = simulation.fleet().movers[yielder].destination;
        while (!wall_before_goal(simulation, yielder)) {
            REQUIRE(simulation.fleet().yields_to_cycle(yielder));
            simulation.tick();
        }
        auto changed = with_one_row_more(simulation);
        REQUIRE(yielding(changed) == 0);
        CHECK(corners_ahead(changed, yielder) > 0);
        CHECK(arrives(changed, yielder, goal));
    }
    SUBCASE("one that left its parking place") {
        auto simulation = corridor(test::with_planner_off(), 1043.5f);
        const Vec2 home = simulation.fleet().movers[0].parking;
        const auto walled_from_home = [&] {
            const auto &mover = simulation.fleet().movers[0];
            return !simulation.floor_plan().grid().clear(mover.body.position, home, mover.body.half_extents,
                                                         kinetra::RouteTies::travel);
        };
        while (!walled_from_home()) {
            REQUIRE(simulation.ticks() < 4000);
            simulation.tick();
        }
        REQUIRE(simulation.fleet().movers[0].goal_source == GoalKind::making_way);
        auto changed = with_one_row_more(simulation);
        REQUIRE(changed.fleet().movers[0].destination == home);
        CHECK(corners_ahead(changed, 0) > 0);
        CHECK(arrives(changed, 0, home));
    }
}

TEST_CASE("an i4sim snapshot keeps every way of a mover and refuses one that it does not know") {
    const auto text = stored(a_shuttle_on_its_way_back_round_the_corner(false).simulation);
    const auto with_way = [&text](const std::string &way) {
        auto other = text;
        const auto line = other.find("\nmover ", other.find("\nfleet "));
        const auto end = other.find('\n', line + 1);
        const auto last = other.rfind(' ', end);
        const auto before = other.rfind(' ', last - 1);
        other.replace(before + 1, last - before - 1, way);
        return other;
    };
    const auto opened = [](const std::string &state) {
        std::istringstream in(state);
        return Simulation::restored(in);
    };
    for (const std::string way : {"0", "1", "2", "3"})
        CHECK(stored(opened(with_way(way))) == with_way(way));
    for (const std::string way : {"4", "-1", "x"})
        CHECK_THROWS_AS(static_cast<void>(opened(with_way(way))), std::runtime_error);
}

namespace {
constexpr float past_the_corridor = 1600;

Simulation going_home_with_a_product(Vec2 home, int held = 300) {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    auto floor = load_blueprint(test::showcase_blueprint("corridor-passing"));
    floor.movers = {{"home", Model::apm4220, home - half},
                    {"out", Model::apm4220, Vec2{300, 1100} - half},
                    {"across", Model::apm4220, Vec2{100, 300} - half}};
    floor.producers = {{"east", Model::kuka, {1900, 1300}, {1822, 622}},
                       {"west", Model::kuka, {300, 100}, {422, 562}}};
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(test::with_planner_off());
    simulation.toggle_producer(1);
    simulation.toggle_mover(1);
    simulation.toggle_mover(2);
    simulation.add_product(ProductKind::trimmer);
    simulation.run();
    const auto &movers = simulation.fleet().movers;
    while (movers[0].body.position.x < 1700) {
        REQUIRE(simulation.ticks() < 2000);
        simulation.tick();
    }
    simulation.toggle_mover(1);
    simulation.toggle_mover(2);
    simulation.toggle_producer(0);
    simulation.tick();
    REQUIRE(movers[0].goal_source == GoalKind::automatic);
    REQUIRE(movers[0].destination == home);
    simulation.toggle_mover(0);
    REQUIRE(simulation.move_to(1, {300, 700}));
    while (movers[1].moving()) {
        REQUIRE(simulation.ticks() < 4000);
        simulation.tick();
    }
    REQUIRE(simulation.move_to(1, {1900, 700}));
    for (int tick = 0; tick < held; ++tick)
        simulation.tick();
    simulation.toggle_mover(0);
    return simulation;
}

void drive_past_the_corridor(Simulation &simulation, bool yields) {
    const auto &mover = simulation.fleet().movers[0];
    while (!(mover.stepped_aside && simulation.fleet().yields_to_cycle(0) == yields &&
             mover.body.position.x > past_the_corridor && wall_before_goal(simulation, 0))) {
        REQUIRE(simulation.ticks() < 6000);
        simulation.tick();
    }
}
}

TEST_CASE("with path planning off a mover whose parking place another crosses still comes home from behind "
          "the corner") {
    const Vec2 home{100, 640};
    for (const bool yields : {true, false}) {
        CAPTURE(yields);
        auto simulation = going_home_with_a_product(home);
        drive_past_the_corridor(simulation, yields);
        const auto &mover = simulation.fleet().movers[0];
        REQUIRE(simulation.move_to(2, {100, 1100}));
        simulation.tick();
        REQUIRE(mover.goal_source == GoalKind::parking_staging);
        REQUIRE(mover.destination != home);
        while (mover.goal_source == GoalKind::parking_staging) {
            REQUIRE(simulation.ticks() < 8000);
            simulation.tick();
        }
        REQUIRE(mover.destination == home);
        CHECK(arrives(simulation, 0, home));
        CHECK(simulation.motion().collisions() == 0);
    }
}

TEST_CASE("with path planning off a mover that gets its work behind the corner drives round it") {
    auto simulation = going_home_with_a_product({100, 640});
    drive_past_the_corridor(simulation, true);
    const Vec2 station = simulation.floor_plan().processing_goals()[1];
    simulation.toggle_mover(2);
    simulation.toggle_producer(1);
    while (simulation.fleet().movers[0].destination != station) {
        REQUIRE(simulation.ticks() < 6000);
        simulation.tick();
    }
    REQUIRE(wall_before_goal(simulation, 0));
    CHECK(corners_ahead(simulation, 0) > 0);
    CHECK(arrives(simulation, 0, station));
}

TEST_CASE("with path planning off a mover that waited at a staging place behind the corner comes home") {
    const Vec2 home{1100, 700};
    auto simulation = going_home_with_a_product(home, 0);
    drive_past_the_corridor(simulation, false);
    const auto &mover = simulation.fleet().movers[0];
    REQUIRE(simulation.move_to(1, {300, 700}));
    while (!(mover.goal_source == GoalKind::parking_staging && mover.lifecycle == MoverLifecycle::idle)) {
        REQUIRE(simulation.ticks() < 6000);
        simulation.tick();
    }
    REQUIRE(mover.body.position.x > past_the_corridor);
    while (mover.destination != home) {
        REQUIRE(simulation.ticks() < 6000);
        simulation.tick();
    }
    REQUIRE(wall_before_goal(simulation, 0));
    CHECK(corners_ahead(simulation, 0) > 0);
    CHECK(arrives(simulation, 0, home));
}

TEST_CASE("with path planning off a mover whose goal a new wall covers goes round the corner to its parking "
          "place") {
    auto [simulation, mover] = a_shuttle_on_its_way_back_round_the_corner(false);
    const Vec2 covered{simulation.fleet().movers[mover].destination.x, 900};
    const Vec2 parking = simulation.fleet().movers[mover].parking;
    REQUIRE(simulation.move_to(mover, covered));
    auto floor = simulation.blueprint();
    floor.zones.push_back({"over the goal", covered - Vec2{100, 100}, {200, 200}});
    auto changed = changed_floor(simulation, floor);
    REQUIRE(changed.fleet().movers[mover].destination == parking);
    REQUIRE(wall_before_goal(changed, mover));
    CHECK(corners_ahead(changed, mover) > 0);
    CHECK(arrives(changed, mover, parking));
}

TEST_CASE("without the wait-for graph a parked mover that makes way keeps to straight lines") {
    auto motion = test::with_planner_off();
    motion.planning.wait_for_graph = motion.planning.demand_parking = false;
    auto simulation = corridor(motion, 443.5f);
    bool made_way = false;
    for (int tick = 0; tick < 4000; ++tick) {
        simulation.tick();
        const auto &parked = simulation.fleet().movers[0];
        made_way = made_way || parked.goal_source == GoalKind::making_way;
        REQUIRE(parked.route.route().size() <= 1);
        REQUIRE_FALSE(parked.stepped_aside);
    }
    CHECK(made_way);
}

TEST_CASE(
    "the stops in reach of a mover that stepped aside are those it finds a way to, past a closed aisle") {
    Blueprint blueprint;
    blueprint.name = "a wall and a closed aisle";
    blueprint.dimension = {1400, 1000};
    blueprint.cell_size = {200, 200};
    blueprint.mover_max_extent = 155;
    blueprint.producer_max_queue = 2;
    blueprint.zones = {{"before the aisle", {600, 400}, {200, 200}},
                       {"past the aisle", {1000, 400}, {200, 200}},
                       {"above the aisle", {800, 200}, {200, 200}},
                       {"below the aisle", {800, 600}, {200, 200}}};
    const Vec2 from{100, 500}, stop{1300, 500};
    blueprint.movers = {{"mover", Model::apm4220, from - mover_spec(Model::apm4220).dimension / 2}};
    detail::FloorPlan floor(blueprint);
    floor.close_aisle(floor.grid().cell({900, 500}), true);
    const auto motion = detail::per_tick_settings(test::with_planner_off(), blueprint.length_scale);
    for (const bool stepped_aside : {false, true}) {
        CAPTURE(stepped_aside);
        auto fleet = Simulation(blueprint).fleet();
        fleet.movers[0].stepped_aside = stepped_aside;
        const bool found = !detail::plan_route(floor, fleet, motion, 0, stop).empty();
        CHECK(found == stepped_aside);
        CHECK(detail::stops_in_reach(floor, fleet.movers[0], motion, {&stop, 1})[0] == found);
    }
}

namespace {
Simulation corridor_with(const std::vector<Vec2> &places) {
    auto floor = load_blueprint(test::showcase_blueprint("corridor-passing"));
    floor.movers.clear();
    for (const Vec2 place : places)
        floor.movers.push_back({std::to_string(floor.movers.size()), Model::apm4220,
                                place - mover_spec(Model::apm4220).dimension / 2});
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(test::with_planner_off());
    simulation.run();
    return simulation;
}

void drive_until(Simulation &simulation, const auto &reached) {
    while (!reached()) {
        REQUIRE(simulation.ticks() < 8000);
        simulation.tick();
    }
}
}

TEST_CASE("with path planning off a parked mover whose place is crossed twice keeps it and comes home") {
    const Vec2 home{1100, 700};
    auto simulation = corridor_with({home, {1900, 700}, {100, 700}});
    const auto &movers = simulation.fleet().movers;
    REQUIRE(simulation.move_to(1, {300, 700}));
    drive_until(simulation, [&] { return movers[1].body.position.x < 600; });
    REQUIRE(simulation.move_to(1, {1900, 700}));
    drive_until(simulation, [&] { return movers[0].goal_source == GoalKind::parking_staging; });
    REQUIRE(movers[0].lifecycle == MoverLifecycle::idle);
    drive_until(simulation, [&] { return movers[0].moving(); });
    REQUIRE(movers[0].goal_source == GoalKind::automatic);
    REQUIRE(wall_before_goal(simulation, 0));
    CHECK(corners_ahead(simulation, 0) > 0);
    CHECK(arrives(simulation, 0, home));
    CHECK(movers[0].parking == home);
}

TEST_CASE("with path planning off a parked mover that came home from its refuge drives straight again") {
    auto simulation = corridor(test::with_planner_off(), 1043.5f);
    const auto &mover = simulation.fleet().movers[0];
    drive_until(simulation, [&] { return mover.goal_source == GoalKind::making_way; });
    drive_until(simulation, [&] { return mover.goal_source != GoalKind::making_way; });
    REQUIRE(stands_on(mover, mover.parking));
    REQUIRE(simulation.move_to(0, {1900, 900}));
    REQUIRE(wall_before_goal(simulation, 0));
    CHECK(corners_ahead(simulation, 0) == 0);
}

TEST_CASE("with path planning off a parked mover behind the corner comes home when the wait-for graph goes "
          "off") {
    const Vec2 home{1100, 700};
    auto simulation = corridor_with({home, {1900, 700}});
    const auto &mover = simulation.fleet().movers[0];
    REQUIRE(simulation.move_to(1, {300, 700}));
    drive_until(simulation,
                [&] { return mover.goal_source == GoalKind::making_way && mover.body.position.x < 500; });
    auto motion = test::with_planner_off();
    motion.planning.wait_for_graph = motion.planning.demand_parking = false;
    simulation.configure_motion(motion);
    REQUIRE(mover.destination != home);
    drive_until(simulation, [&] { return mover.destination == home; });
    CHECK(mover.goal_source == GoalKind::making_way);
    REQUIRE(wall_before_goal(simulation, 0));
    CHECK(corners_ahead(simulation, 0) > 0);
    auto changed = with_one_row_more(simulation);
    CHECK(corners_ahead(changed, 0) > 0);
    CHECK(arrives(simulation, 0, home));
    CHECK(arrives(changed, 0, home));
}

TEST_CASE("with path planning off a parked mover makes way for one that comes back round the corner") {
    const Vec2 mouth{1700, 700};
    auto simulation = corridor_with({{300, 700}, {1900, 700}, mouth});
    const auto &movers = simulation.fleet().movers;
    REQUIRE(simulation.move_to(2, {2100, 300}));
    drive_until(simulation, [&] { return !movers[2].moving(); });
    const Vec2 goal{300, 700};
    REQUIRE(simulation.move_to(0, {1900, 700}));
    REQUIRE(simulation.move_to(1, goal));
    drive_until(simulation,
                [&] { return movers[1].stepped_aside && !simulation.fleet().yields_to_cycle(1); });
    simulation.toggle_mover(1);
    REQUIRE(simulation.move_to(2, mouth));
    drive_until(simulation, [&] { return !movers[2].moving(); });
    simulation.toggle_mover(1);
    REQUIRE(wall_before_goal(simulation, 1));
    simulation.record_events(true);
    CHECK(arrives(simulation, 1, goal));
    const auto asked = [&](EventKind kind) { return test::count(simulation.event_log().events(), kind); };
    CHECK(asked(EventKind::make_way_started) == 1);
    CHECK(asked(EventKind::make_way_unavailable) == 0);
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("a mover that stepped aside drives on round corners from beside the center of its cell") {
    const auto blueprint = load_blueprint(test::showcase_blueprint("corridor-passing"));
    const detail::FloorPlan floor(blueprint);
    detail::Traffic traffic(floor);
    detail::PredictivePassing passing;
    detail::EventLog log;
    auto settings = test::with_planner_off();
    settings.numerics.route_ties_by_travel = false;
    const auto motion = detail::per_tick_settings(settings, blueprint.length_scale);
    const Vec2 beside{1662.5f, 760}, center{1700, 700}, goal{300, 700};
    for (const bool stepped_aside : {true, false}) {
        CAPTURE(stepped_aside);
        auto fleet = Simulation(blueprint).fleet();
        auto &mover = fleet.movers[1];
        mover.body.position = beside;
        mover.stepped_aside = stepped_aside;
        REQUIRE(detail::plan_route(floor, fleet, motion, 1, goal).empty());
        detail::Goals{floor, fleet, traffic, passing, log, motion, 0}.resume(mover, goal);
        REQUIRE(mover.moving());
        CHECK((mover.route.route().front() == center) == stepped_aside);
        CHECK((mover.route.route().size() > 1) == stepped_aside);
    }
}

TEST_CASE("with path planning off a mover that stepped aside drives straight where no wall is before it") {
    const auto blueprint = load_blueprint(test::showcase_blueprint("corridor-passing"));
    const detail::FloorPlan floor(blueprint);
    const auto motion = detail::per_tick_settings(test::with_planner_off(), blueprint.length_scale);
    auto fleet = Simulation(blueprint).fleet();
    fleet.movers[1].stepped_aside = true;
    fleet.movers[1].body.position = {1700, 300};
    const Vec2 clear{1700, 1100}, walled{300, 700};
    CHECK(detail::plan_route(floor, fleet, motion, 1, clear) == std::vector{clear});
    CHECK(detail::plan_route(floor, fleet, motion, 1, walled).size() > 1);
}

TEST_CASE("with path planning off the mover let pass goes round a held mover, out of a corridor") {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    auto floor = load_blueprint(test::showcase_blueprint("corridor-passing"));
    floor.movers.clear();
    for (const float x : {500.0f, 1700.0f, 300.0f, 1900.0f})
        floor.movers.push_back({std::to_string(int(x)), Model::apm4220, Vec2{x, 700} - half});
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(test::with_planner_off());
    const std::vector<Vec2> goals{{2100, 700}, {100, 700}};
    for (const std::size_t i : {0U, 1U})
        REQUIRE(simulation.move_to(i, goals[i]));
    simulation.run();
    for (const std::size_t i : {2U, 3U})
        simulation.toggle_mover(i);
    Observed observed;
    while (yielding(simulation) == 0) {
        REQUIRE(simulation.ticks() < 4000);
        for (const std::size_t i : {0U, 1U})
            REQUIRE(simulation.fleet().movers[i].route.route().size() <= 1);
        observed.tick(simulation);
    }
    const std::size_t passes = simulation.fleet().yields_to_cycle(0) ? 1 : 0;
    const std::size_t held = passes == 0 ? 3 : 2;
    REQUIRE(simulation.fleet().movers[held].operator_held);
    REQUIRE(straight_way_hits(simulation, passes, held));
    REQUIRE(simulation.fleet().movers[passes].route.route().size() <= 1);
    while (simulation.fleet().movers[passes].route.route().size() <= 1) {
        REQUIRE(simulation.fleet().yields_to_cycle(1 - passes));
        REQUIRE(simulation.ticks() < 4000);
        REQUIRE_FALSE(simulation.fleet().movers[passes].stepped_aside);
        observed.tick(simulation);
    }
    CHECK(simulation.fleet().movers[passes].destination == goals[passes]);
    while (simulation.ticks() < 8000)
        observed.tick(simulation);
    for (const std::size_t i : {0U, 1U})
        CHECK(stands_on(simulation.fleet().movers[i], goals[i]));
    CHECK(observed.planning.longest_standstill() < 5);
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("with path planning off only the blocked mover gets corners, the others drive straight") {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    Blueprint floor;
    floor.name = "a parked mover, a free way and a wall";
    floor.dimension = {2200, 1400};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.zones = {{"wall", {1000, 1000}, {200, 200}}};
    const std::vector<Vec2> starts{{300, 300}, {300, 700}, {300, 1100}, {1100, 300}};
    const std::vector<Vec2> goals{{1900, 300}, {1900, 700}, {1900, 1100}};
    for (std::size_t i = 0; i < starts.size(); ++i)
        floor.movers.push_back({std::to_string(i), Model::apm4220, starts[i] - half});
    const std::size_t blocked = 0, free = 1, walled = 2, parked = 3;
    Simulation simulation(floor);
    simulation.set_workload(false);
    auto motion = test::with_planner_off();
    motion.path_planning = true;
    simulation.configure_motion(motion);
    REQUIRE(detail::plan_route(simulation.floor_plan(), simulation.fleet(),
                               detail::per_tick_settings(motion, floor.length_scale), walled, goals[walled])
                .size() > 1);
    simulation.configure_motion(test::with_planner_off());
    for (std::size_t i = 0; i < goals.size(); ++i)
        REQUIRE(simulation.move_to(i, goals[i]));
    REQUIRE(straight_way_hits(simulation, blocked, parked));
    REQUIRE(wall_before_goal(simulation, walled));
    simulation.run();
    bool goes_round = false;
    for (int tick = 0; tick < 4000; ++tick) {
        const bool stepped_aside = simulation.fleet().movers[blocked].stepped_aside;
        simulation.tick();
        const auto &movers = simulation.fleet().movers;
        if (!goes_round && movers[blocked].route.route().size() > 1) {
            goes_round = true;
            CHECK(blocked_by_a_mover(simulation, blocked));
            CHECK_FALSE(stepped_aside);
        }
        for (const std::size_t i : {free, walled}) {
            REQUIRE(simulation.wait_graph().holders(i).empty());
            REQUIRE(movers[i].route.route().size() <= 1);
        }
    }
    CHECK(goes_round);
    CHECK(stands_on(simulation.fleet().movers[blocked], goals[blocked]));
    CHECK(stands_on(simulation.fleet().movers[free], goals[free]));
    CHECK(simulation.fleet().movers[walled].moving());
    CHECK(simulation.fleet().movers[walled].body.position.x < 1000);
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("with path planning off a mover let pass that another stops before a wall keeps its corners until "
          "it arrives") {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    Blueprint floor;
    floor.name = "a mover in the way, a wall and a mover that stops on the way round";
    floor.dimension = {2200, 1400};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.zones = {{"wall", {1200, 0}, {200, 600}}};
    const std::vector<Vec2> starts{{300, 500}, {700, 500}, {1100, 1100}};
    for (std::size_t i = 0; i < starts.size(); ++i)
        floor.movers.push_back({std::to_string(i), Model::apm4220, starts[i] - half});
    const Vec2 goal{1900, 500};
    for (const bool head_on : {false, true}) {
        CAPTURE(head_on);
        Simulation simulation(floor);
        simulation.set_workload(false);
        simulation.configure_motion(test::with_planner_off());
        REQUIRE(simulation.move_to(0, goal));
        if (head_on)
            REQUIRE(simulation.move_to(1, {100, 500}));
        simulation.run();
        const auto &fleet = simulation.fleet();
        while (fleet.movers[0].route.route().size() <= 1) {
            REQUIRE(simulation.ticks() < 1000);
            simulation.tick();
        }
        REQUIRE(blocked_by_a_mover(simulation, 0));
        REQUIRE(fleet.movers[1].moving() == head_on);
        while (fleet.movers[0].body.position.x < 720) {
            REQUIRE(simulation.ticks() < 1000);
            simulation.tick();
        }
        REQUIRE(simulation.move_to(2, {1100, 700}));
        const auto planned = fleet.timers.replans;
        while (fleet.timers.replans == planned) {
            REQUIRE(simulation.ticks() < 2000);
            REQUIRE(corners_ahead(simulation, 0) > 0);
            simulation.tick();
        }
        const auto motion = detail::per_tick_settings(test::with_planner_off(), floor.length_scale);
        REQUIRE(fleet.progress[0].no_progress > motion.obstruction);
        REQUIRE(simulation.wait_graph().holders(0).empty());
        REQUIRE(wall_before_goal(simulation, 0));
        CHECK(corners_ahead(simulation, 0) > 0);
        std::istringstream state(stored(simulation));
        auto restored = Simulation::restored(state);
        CHECK(stored(restored) == stored(simulation));
        CHECK(arrives(simulation, 0, goal));
        CHECK(arrives(restored, 0, goal));
        CHECK(stored(restored) == stored(simulation));
        CHECK(simulation.motion().collisions() == 0);
    }
}

TEST_CASE("with path planning off a mover in the factory gets corners only when a mover blocks it") {
    std::size_t turned = 0;
    for (const std::uint32_t seed : {1U, 2U}) {
        CAPTURE(seed);
        auto simulation = factory(test::with_planner_off(), seed);
        REQUIRE_FALSE(simulation.motion_settings().path_planning);
        REQUIRE_FALSE(simulation.motion_settings().route_recovery);
        std::vector<bool> straight(simulation.fleet().movers.size(), true);
        std::vector<bool> stepped_aside(straight.size(), false);
        for (int tick = 0; tick < 20000; ++tick) {
            simulation.tick();
            const auto &movers = simulation.fleet().movers;
            for (std::size_t i = 0; i < movers.size(); ++i) {
                const bool was_straight = straight[i];
                straight[i] = movers[i].route.route().size() <= 1;
                const bool had_stepped_aside = stepped_aside[i];
                stepped_aside[i] = movers[i].stepped_aside;
                if (!was_straight || straight[i] || had_stepped_aside ||
                    simulation.fleet().yields_to_cycle(i) || movers[i].goal_source == GoalKind::making_way)
                    continue;
                ++turned;
                CHECK(blocked_by_a_mover(simulation, i));
            }
        }
        CHECK(simulation.motion().collisions() == 0);
    }
    CHECK(turned > 0);
}

namespace {
Simulation behind_a_mover_and_a_wall(
    const std::function<Vec2(Vec2)> &placed = [](Vec2 place) { return place; }, float side = 400) {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    const auto corner = placed({2200, 2 * side + 200}), wall = placed({1500, side + 100});
    Blueprint floor;
    floor.name = "a mover in the way, and a wall behind it";
    floor.dimension = {std::max(corner.x, placed({0, 0}).x), std::max(corner.y, placed({0, 0}).y)};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.zones = {{"wall", wall - Vec2{100, 100}, {200, 200}}};
    for (const float x : {300.0f, 1100.0f})
        floor.movers.push_back({std::to_string(int(x)), Model::apm4220, placed({x, side + 100}) - half});
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(test::with_planner_off());
    REQUIRE(simulation.move_to(0, placed({1900, side + 100})));
    REQUIRE(wall_before_goal(simulation, 0));
    REQUIRE(corners_ahead(simulation, 0) == 0);
    simulation.run();
    return simulation;
}

void tick_until(Simulation &simulation, const std::function<bool()> &reached) {
    while (!reached()) {
        REQUIRE(simulation.ticks() < 4000);
        simulation.tick();
    }
}

Simulation let_pass_before_the_wall() {
    auto simulation = behind_a_mover_and_a_wall();
    tick_until(simulation, [&] { return corners_ahead(simulation, 0) > 0; });
    tick_until(simulation, [&] { return simulation.fleet().movers[0].body.position.x > 1120; });
    REQUIRE(wall_before_goal(simulation, 0));
    return simulation;
}
}

TEST_CASE("with path planning off a mover goes round one that stands in its way, broken down or sent there") {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2, goal{1900, 500}, place{1100, 500};
    Blueprint floor;
    floor.name = "an open floor";
    floor.dimension = {2200, 1000};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.movers = {{"0", Model::apm4220, Vec2{300, 500} - half},
                    {"1", Model::apm4220, Vec2{1100, 300} - half}};
    for (const bool broken_down : {false, true}) {
        CAPTURE(broken_down);
        Simulation simulation(floor);
        simulation.set_workload(false);
        simulation.configure_motion(test::with_planner_off());
        REQUIRE(simulation.move_to(1, place));
        simulation.run();
        tick_until(simulation, [&] { return stands_on(simulation.fleet().movers[1], place); });
        if (broken_down)
            simulation.toggle_mover(1);
        REQUIRE(simulation.move_to(0, goal));
        CHECK(arrives(simulation, 0, goal));
        CHECK(stands_on(simulation.fleet().movers[1], place));
        CHECK(simulation.motion().collisions() == 0);
    }
}

TEST_CASE("with path planning off one that broke down gives a mover in its refuge no way out at once") {
    auto scene = head_on_after_a_remedy(200);
    const Vec2 refuge = scene.refuge(1);
    scene.switch_path_planning_off();
    scene.place(1, refuge);
    scene.steer();
    scene.drive(0, 2);
    scene.break_down(2);
    const auto remedies = scene.remedies(1);
    for (std::uint64_t tick = 0; tick < scene.retry(); ++tick) {
        scene.wait_along({{1, 2}}, 1);
        REQUIRE(scene.yields_still(1));
        REQUIRE(scene.refuge(1) == refuge);
        REQUIRE(scene.remedies(1) == remedies);
    }
}

TEST_CASE(
    "with path planning off a mover in a cycle gets one remedy, also when one that broke down blocks it") {
    for (const bool blocked : {false, true}) {
        CAPTURE(blocked);
        SealedPassage scene(passage(600, {{900, 300}, {1100, 300}, {2100, 100}}), {2100, 300});
        scene.switch_path_planning_off();
        scene.send(1, {100, 300});
        scene.break_down(2);
        std::vector<kinetra::DirectedEdge> waits{{0, 1}, {1, 0}};
        if (blocked)
            waits.push_back({0, 2});
        scene.wait_along(waits, 1);
        CHECK(scene.mover(0).route.route().size() > 1);
        CHECK(scene.remedies(0) == 1);
    }
}

TEST_CASE(
    "with path planning off a parked mover beside the way is asked to leave, and nobody drives round it") {
    SealedPassage scene(passage(400, {{900, 500}, {1100, 300}}), {1700, 500});
    scene.switch_path_planning_off();
    scene.wait_for(1, 1);
    CHECK_FALSE(scene.makes_way(1));
    CHECK(scene.remedies(0) == 0);
    scene.wait_for(1, scene.retry());
    CHECK(scene.makes_way(1));
    CHECK(scene.remedies(0) == 1);
}

TEST_CASE("with path planning off a mover held by a broken down and a parked one arrives in either order") {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2, goal{1900, 500};
    const Vec2 breakdown{1060, 660}, parking{1020, 500};
    for (const std::size_t broken : {1U, 2U}) {
        CAPTURE(broken);
        const std::size_t parked = 3 - broken;
        Blueprint floor;
        floor.name = "a broken down and a parked mover before two walls";
        floor.dimension = {2200, 1800};
        floor.cell_size = {200, 200};
        floor.mover_max_extent = 155;
        floor.producer_max_queue = 2;
        floor.zones = {{"low", {800, 200}, {200, 200}}, {"high", {1200, 600}, {200, 200}}};
        for (const Vec2 place :
             {Vec2{300, 900}, broken == 1 ? breakdown : parking, broken == 1 ? parking : breakdown})
            floor.movers.push_back({std::to_string(floor.movers.size()), Model::apm4220, place - half});
        Simulation simulation(floor);
        simulation.set_workload(false);
        simulation.configure_motion(test::with_planner_off());
        REQUIRE(simulation.move_to(0, goal));
        simulation.toggle_mover(broken);
        simulation.run();
        tick_until(simulation, [&] { return simulation.wait_graph().holders(0).size() == 2; });
        CHECK(arrives(simulation, 0, goal));
        tick_until(simulation, [&] { return stands_on(simulation.fleet().movers[parked], parking); });
        CHECK(stands_on(simulation.fleet().movers[broken], breakdown));
        CHECK(simulation.motion().collisions() == 0);
    }
}

TEST_CASE("with path planning off a parked mover and the one that passes it get home though FORCE fell") {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    const Vec2 goal{1900, 2338.5f}, parking{1100, 2338.5f};
    Blueprint floor;
    floor.name = "a mover parked at the edge";
    floor.dimension = {2200, 2400};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.movers = {{"0", Model::apm4220, Vec2{300, goal.y} - half}, {"1", Model::apm4220, parking - half}};
    for (const std::uint64_t fall : {880U, 940U, 1000U}) {
        CAPTURE(fall);
        Simulation simulation(floor);
        simulation.set_workload(false);
        const auto motion = test::with_planner_off();
        simulation.configure_motion(motion);
        REQUIRE(simulation.move_to(0, goal));
        simulation.run();
        tick_until(simulation, [&] { return simulation.ticks() == fall; });
        auto low = motion;
        low.acceleration_limit = 0.02;
        simulation.configure_motion(low);
        tick_until(simulation, [&] { return simulation.ticks() == fall + 400; });
        const auto &movers = simulation.fleet().movers;
        REQUIRE(std::ranges::any_of(
            movers, [&](const Mover &mover) { return mover.body.position.y + half.y > floor.dimension.y; }));
        simulation.configure_motion(motion);
        CHECK(arrives(simulation, 0, goal));
        tick_until(simulation, [&] { return !movers[0].moving() && !movers[1].moving(); });
        CHECK(stands_on(movers[0], goal));
        CHECK(stands_on(movers[1], parking));
    }
}

TEST_CASE(
    "with path planning off a shuttle goes round its partner that waits at its far end, and both turn") {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    const std::vector<Vec2> starts{{300, 500}, {1100, 300}}, ends{{1900, 500}, {1100, 500}};
    Blueprint floor;
    floor.name = "a shuttle that ends on the way of its partner";
    floor.dimension = {2200, 1000};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    for (const Vec2 start : starts)
        floor.movers.push_back({std::to_string(floor.movers.size()), Model::apm4220, start - half});
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(test::with_planner_off());
    for (const std::size_t i : {0U, 1U})
        REQUIRE(simulation.shuttle(i, ends[i]));
    simulation.run();
    const auto &movers = simulation.fleet().movers;
    tick_until(simulation, [&] { return stands_on(movers[1], ends[1]); });
    REQUIRE(straight_way_hits(simulation, 0, 1));
    tick_until(simulation, [&] { return stands_on(movers[0], ends[0]); });
    CHECK(stands_on(movers[1], ends[1]));
    tick_until(simulation,
               [&] { return stands_on(movers[0], starts[0]) && stands_on(movers[1], starts[1]); });
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("with path planning off a blocked mover goes round mover and wall, whichever way the floor lies") {
    const std::vector<std::function<Vec2(Vec2)>> ways{
        [](Vec2 p) { return p; }, [](Vec2 p) { return Vec2{2200 - p.x, p.y}; },
        [](Vec2 p) { return Vec2{p.y, p.x}; }, [](Vec2 p) { return Vec2{p.y, 2200 - p.x}; }};
    for (std::size_t way = 0; way < ways.size(); ++way) {
        CAPTURE(way);
        auto simulation = behind_a_mover_and_a_wall(ways[way]);
        CHECK(arrives(simulation, 0, ways[way]({1900, 500})));
        CHECK(stands_on(simulation.fleet().movers[1], ways[way]({1100, 500})));
        CHECK(simulation.motion().collisions() == 0);
    }
}

TEST_CASE("with path planning off a mover that was let pass drives straight again once it has arrived") {
    auto simulation = let_pass_before_the_wall();
    REQUIRE(arrives(simulation, 0, {1900, 500}));
    tick_until(simulation, [&] { return !simulation.fleet().movers[0].moving(); });
    REQUIRE(simulation.move_to(0, {1300, 500}));
    REQUIRE(wall_before_goal(simulation, 0));
    for (int tick = 0; tick < 1200; ++tick) {
        REQUIRE(corners_ahead(simulation, 0) == 0);
        simulation.tick();
    }
    CHECK(simulation.fleet().movers[0].body.position.x > 1600);
}

TEST_CASE(
    "with path planning off a mover let pass keeps its corners through whatever plans its route again") {
    const auto simulation = let_pass_before_the_wall();
    const auto goes_on_round = [](Simulation run) {
        REQUIRE(wall_before_goal(run, 0));
        CHECK(corners_ahead(run, 0) > 0);
        CHECK(arrives(run, 0, {1900, 500}));
        CHECK(run.motion().collisions() == 0);
    };
    SUBCASE("the floor changes elsewhere") {
        goes_on_round(with_one_row_more(simulation));
    }
    SUBCASE("path planning goes on, and off again") {
        auto run = simulation;
        auto motion = test::with_planner_off();
        motion.path_planning = true;
        run.configure_motion(motion);
        run.configure_motion(test::with_planner_off());
        goes_on_round(run);
    }
}

TEST_CASE(
    "with path planning off a mover let pass goes round by the aisle that is open, and by no closed one") {
    auto simulation = behind_a_mover_and_a_wall([](Vec2 place) { return place; }, 200);
    const auto &mover = simulation.fleet().movers[0];
    const auto &plan = simulation.floor_plan();
    tick_until(simulation, [&] { return corners_ahead(simulation, 0) > 0; });
    const auto route = mover.route.route();
    const bool low = std::ranges::any_of(route, [](Vec2 corner) { return corner.y < 200; });
    const auto aisle = [&](bool lowest) {
        return std::size_t(plan.grid().cell({1500, lowest ? 100.0f : 500.0f}));
    };
    const auto close = [&](bool lowest, bool closed) {
        REQUIRE(simulation.disrupt({DisruptionKind::aisle_block, aisle(lowest), closed}));
    };
    const auto tick_outside = [&](int ticks) {
        for (int tick = 0; tick < ticks && mover.moving(); ++tick) {
            simulation.tick();
            REQUIRE_FALSE(plan.closed_cell(plan.grid().cell(mover.body.position)));
        }
    };
    close(low, true);
    SUBCASE("the other aisle is open") {
        tick_outside(3000);
        CHECK(stands_on(mover, {1900, 300}));
    }
    SUBCASE("the other aisle is closed too, until later") {
        close(!low, true);
        tick_outside(2000);
        CHECK(mover.body.position.x < 1000);
        close(!low, false);
        tick_outside(3000);
        CHECK(stands_on(mover, {1900, 300}));
    }
    CHECK(simulation.motion().collisions() == 0);
}

namespace {
std::vector<Blueprint> shifted_shuttle_starts(unsigned set) {
    const auto floor = load_blueprint(test::showcase_blueprint("corridor-passing"));
    std::mt19937 rng(set);
    const auto shift = [&rng] { return (float(rng() % 2001) / 1000 - 1) * 130; };
    std::vector<Blueprint> starts(64, floor);
    for (auto &start : starts)
        for (auto &mover : start.movers) {
            mover.position.x += shift();
            mover.position.y += shift();
        }
    return starts;
}

MotionSettings with_planning(bool path_planning, bool reservations) {
    auto motion = test::with_planner_off();
    motion.path_planning = path_planning;
    motion.planning.reservations = reservations;
    return motion;
}

class ShuttlePair {
  public:
    ShuttlePair(const Blueprint &start, const MotionSettings &motion) : simulation(start) {
        simulation.set_workload(false);
        simulation.configure_motion(motion);
        for (const std::size_t i : {0U, 1U})
            ends_[i][0] = simulation.fleet().movers[i].body.position;
        REQUIRE(simulation.shuttle(0, {1900, 700}));
        REQUIRE(simulation.shuttle(1, {300, 700}));
        for (const std::size_t i : {0U, 1U})
            ends_[i][1] = simulation.fleet().movers[i].destination;
        simulation.run();
    }

    void tick() {
        simulation.tick();
        for (const std::size_t i : {0U, 1U}) {
            const auto &mover = simulation.fleet().movers[i];
            if (mover.goal_source != GoalKind::manual || !mover.moving())
                continue;
            const std::size_t heading = kinetra::distance(mover.destination, ends_[i][1]) <
                                                kinetra::distance(mover.destination, ends_[i][0])
                                            ? 1
                                            : 0;
            turns[i] += heading == heading_[i] ? 0U : 1U;
            heading_[i] = heading;
        }
    }

    void run(double seconds) {
        const double until = simulation.time() + seconds;
        while (simulation.time() < until)
            tick();
    }

    bool both_turn_within(double seconds) {
        const auto before = turns;
        run(seconds);
        return turns[0] > before[0] && turns[1] > before[1];
    }

    Vec2 end(std::size_t mover) const { return ends_[mover][heading_[mover]]; }

    bool makes_way(std::size_t mover) const {
        return simulation.fleet().movers[mover].goal_source == GoalKind::making_way;
    }

    std::optional<std::size_t> home_alone() const {
        const auto &movers = simulation.fleet().movers;
        for (const std::size_t i : {0U, 1U})
            if (kinetra::distance(movers[i].body.position, end(i)) < 1 && movers[1 - i].moving())
                return i;
        return std::nullopt;
    }

    bool shuts_its_partner_in(std::size_t home) const {
        auto held = *this;
        held.simulation.toggle_mover(home);
        held.run(30);
        return held.simulation.fleet().movers[1 - home].moving();
    }

    Simulation simulation;
    std::array<std::size_t, 2> turns{};

  private:
    std::array<std::array<Vec2, 2>, 2> ends_{};
    std::array<std::size_t, 2> heading_{1, 1};
};

struct ShutIn {
    ShuttlePair pair;
    std::size_t home, partner;
};

ShutIn a_shuttle_shut_in_by_its_partner_at_home(bool path_planning, bool reservations) {
    const std::size_t start = reservations ? 2 : 26;
    ShuttlePair pair(shifted_shuttle_starts(1808)[start], with_planning(path_planning, reservations));
    std::optional<std::size_t> home;
    while (true) {
        REQUIRE(pair.simulation.time() < 30);
        const auto before = std::exchange(home, pair.home_alone());
        if (home && home != before && pair.shuts_its_partner_in(*home))
            break;
        pair.tick();
    }
    const auto &mover = pair.simulation.fleet().movers[*home];
    REQUIRE(pair.simulation.shuttle().contains(*home));
    REQUIRE(kinetra::distance(mover.body.position, mover.parking) < 1);
    return {pair, *home, 1 - *home};
}

struct PlanningCase {
    bool path_planning, reservations;
};
constexpr std::array planning_cases{PlanningCase{false, false}, PlanningCase{true, false},
                                    PlanningCase{true, true}};
}

TEST_CASE("a shuttle at home that shuts its partner in makes way, comes home, and then both turn") {
    for (const auto [path_planning, reservations] : planning_cases) {
        CAPTURE(path_planning);
        CAPTURE(reservations);
        auto [pair, home, partner] = a_shuttle_shut_in_by_its_partner_at_home(path_planning, reservations);
        const Vec2 place = pair.end(home), goal = pair.end(partner);
        const auto turns = pair.turns;
        bool made_way = false, arrived = false, came_home = false;
        const double until = pair.simulation.time() + 30;
        while (pair.turns == turns && pair.simulation.time() < until) {
            pair.tick();
            made_way |= pair.makes_way(home);
            arrived |= stands_on(pair.simulation.fleet().movers[partner], goal);
            came_home |= made_way && stands_on(pair.simulation.fleet().movers[home], place);
            REQUIRE(pair.simulation.shuttle().contains(home));
            REQUIRE(pair.simulation.shuttle().contains(partner));
        }
        CHECK(made_way);
        CHECK(arrived);
        CHECK(came_home);
        CHECK(pair.turns == std::array{turns[0] + 1, turns[1] + 1});
        CHECK(pair.simulation.motion().collisions() == 0);
    }
}

TEST_CASE("two shuttles of which one shut the other in keep turning for two minutes, whatever plans them") {
    const auto start = shifted_shuttle_starts(1808)[26];
    for (const auto [path_planning, reservations] : planning_cases) {
        CAPTURE(path_planning);
        CAPTURE(reservations);
        ShuttlePair pair(start, with_planning(path_planning, reservations));
        for (const int from : {0, 30, 60, 90}) {
            CAPTURE(from);
            CHECK(pair.both_turn_within(30));
        }
        CHECK(pair.simulation.motion().collisions() == 0);
    }
}

namespace {
void still_turns_in_the_last_half_minute_of_two(unsigned set, bool reservations) {
    const auto starts = shifted_shuttle_starts(set);
    for (std::size_t start = 0; start < starts.size(); ++start) {
        CAPTURE(start);
        ShuttlePair pair(starts[start], with_planning(true, reservations));
        pair.run(90);
        CHECK(pair.both_turn_within(30));
    }
}
}

TEST_CASE("with path planning on two shuttles still turn after a minute and a half, from 64 shifted starts" *
          doctest::test_suite("long")) {
    still_turns_in_the_last_half_minute_of_two(1808, false);
}

TEST_CASE("with path planning on two shuttles still turn after a minute and a half, from 64 other starts" *
          doctest::test_suite("long")) {
    still_turns_in_the_last_half_minute_of_two(1968, false);
}

TEST_CASE("with reservations two shuttles still turn after a minute and a half, from 64 shifted starts" *
          doctest::test_suite("long")) {
    still_turns_in_the_last_half_minute_of_two(1808, true);
}

TEST_CASE("with reservations two shuttles still turn after a minute and a half, from 64 other starts" *
          doctest::test_suite("long")) {
    still_turns_in_the_last_half_minute_of_two(1968, true);
}

TEST_CASE("a shuttle that is away from home to make way goes on from a snapshot as the run does" *
          doctest::test_suite("long")) {
    for (const auto [path_planning, reservations] : planning_cases) {
        CAPTURE(path_planning);
        CAPTURE(reservations);
        auto [pair, home, partner] = a_shuttle_shut_in_by_its_partner_at_home(path_planning, reservations);
        const Vec2 place = pair.end(home);
        const auto turns = pair.turns;
        const double until = pair.simulation.time() + 30;
        std::size_t away = 0;
        bool drives_off = false, waits = false, drives_home = false;
        while (pair.turns == turns && pair.simulation.time() < until) {
            pair.tick();
            if (!pair.makes_way(home))
                continue;
            const auto &mover = pair.simulation.fleet().movers[home];
            const bool returns = kinetra::distance(mover.destination, place) < 1;
            drives_off |= mover.moving() && !returns;
            waits |= !mover.moving();
            drives_home |= mover.moving() && returns;
            const auto text = stored(pair.simulation);
            std::istringstream in(text);
            REQUIRE(stored(Simulation::restored(in)) == text);
            if (away++ % 50 == 0)
                goes_on_after_a_snapshot(pair.simulation);
        }
        CHECK(away > 0);
        CHECK(drives_off);
        CHECK(waits);
        CHECK(drives_home);
    }
}

TEST_CASE("a floor change while a shuttle makes way for its partner leaves both turning") {
    for (const auto [path_planning, reservations] : planning_cases) {
        CAPTURE(path_planning);
        CAPTURE(reservations);
        auto [pair, home, partner] = a_shuttle_shut_in_by_its_partner_at_home(path_planning, reservations);
        const auto turns = pair.turns;
        const double until = pair.simulation.time() + 30;
        std::size_t away = 0;
        while (pair.turns == turns && pair.simulation.time() < until) {
            pair.tick();
            if (!pair.makes_way(home) || away++ % 200 != 0)
                continue;
            CAPTURE(pair.simulation.time());
            auto changed = pair;
            changed.simulation = with_one_row_more(pair.simulation);
            CHECK(changed.both_turn_within(30));
            CHECK(changed.simulation.shuttle().contains(home));
            CHECK(changed.simulation.shuttle().contains(partner));
            CHECK(changed.simulation.motion().collisions() == 0);
        }
        CHECK(away > 200);
    }
}

namespace {
class TurnedShuttle {
  public:
    explicit TurnedShuttle(float gap_to_wall)
        : blueprint_(with_gap(gap_to_wall)), floor_(blueprint_), traffic_(floor_),
          fleet_(Simulation(blueprint_).fleet()), step_(detail::per_tick_settings(test::with_planner_off())) {
        for (const std::size_t i : {0U, 1U}) {
            homes_[i] = detail::trip_end(floor_, step_, fleet_.movers[i].body, fleet_.movers[i].parking);
            shuttle_.join(i, homes_[i], far_[i]);
            put(i, GoalKind::automatic, MoverLifecycle::idle, far_[i]);
        }
    }

    void put(std::size_t mover, GoalKind kind, MoverLifecycle lifecycle, Vec2 place) {
        auto &m = fleet_.movers[mover];
        m.goal_source = kind;
        m.lifecycle = lifecycle;
        m.body.position = m.destination = place;
    }
    void park_at(std::size_t mover, Vec2 place) { fleet_.movers[mover].parking = place; }
    std::size_t turns() {
        const detail::Goals goals{floor_, fleet_, traffic_, passing_, log_, step_, 0};
        return shuttle_.update(goals, 0).size();
    }
    bool contains(std::size_t mover) const { return shuttle_.contains(mover); }
    Vec2 home(std::size_t mover) const { return homes_[mover]; }
    Vec2 parking(std::size_t mover) const { return fleet_.movers[mover].parking; }

  private:
    static Blueprint with_gap(float gap_to_wall) {
        auto floor = load_blueprint(test::showcase_blueprint("corridor-passing"));
        floor.movers[0].position.x = gap_to_wall;
        return floor;
    }

    Blueprint blueprint_;
    detail::FloorPlan floor_;
    detail::Traffic traffic_;
    detail::PredictivePassing passing_;
    detail::EventLog log_;
    detail::Fleet fleet_;
    detail::PerTickSettings step_;
    detail::Shuttle shuttle_;
    std::array<Vec2, 2> far_{Vec2{1900, 700}, Vec2{300, 700}}, homes_{};
};
}

TEST_CASE(
    "a shuttle that is on its way back to its own end stays in the shuttle and turns once it is there") {
    const Vec2 refuge{300, 500};
    for (const float gap_to_wall : {1.F, 243.5F}) {
        CAPTURE(gap_to_wall);
        for (const GoalKind kind : {GoalKind::making_way, GoalKind::parking_staging, GoalKind::automatic})
            for (const auto lifecycle : {MoverLifecycle::idle, MoverLifecycle::moving}) {
                CAPTURE(static_cast<int>(kind));
                CAPTURE(static_cast<int>(lifecycle));
                if (kind == GoalKind::automatic && lifecycle == MoverLifecycle::idle)
                    continue;
                const bool makes_way = kind == GoalKind::making_way;
                TurnedShuttle shuttles(gap_to_wall);
                REQUIRE((shuttles.home(0) == shuttles.parking(0)) == (gap_to_wall != 1));
                auto outbound = shuttles;
                outbound.put(0, kind, lifecycle, refuge);
                CHECK(outbound.turns() == (makes_way ? 0 : 1));
                CHECK(outbound.contains(0) == makes_way);

                REQUIRE(shuttles.turns() == 2);
                shuttles.put(0, kind, lifecycle, refuge);
                shuttles.put(1, GoalKind::automatic, MoverLifecycle::idle, shuttles.home(1));
                auto parks_elsewhere = shuttles;
                parks_elsewhere.park_at(0, {300, 900});
                CHECK(parks_elsewhere.turns() == (makes_way ? 0 : 1));
                CHECK(parks_elsewhere.contains(0) == makes_way);

                CHECK(shuttles.turns() == 0);
                CHECK(shuttles.contains(0));
                shuttles.put(0, GoalKind::automatic, MoverLifecycle::idle, shuttles.home(0));
                CHECK(shuttles.turns() == 2);
            }
    }
}

TEST_CASE("a shuttle that breaks down on its way back gets past its partner that came home meanwhile") {
    for (const bool path_planning : {false, true}) {
        CAPTURE(path_planning);
        auto [simulation, broken] = a_shuttle_on_its_way_back_round_the_corner(path_planning);
        const std::size_t partner = 1 - broken;
        const auto &movers = simulation.fleet().movers;
        const Vec2 goal = movers[broken].destination, home = movers[partner].destination;
        simulation.toggle_mover(broken);
        for (int tick = 0; tick < 300; ++tick)
            simulation.tick();
        simulation.toggle_mover(broken);
        REQUIRE(stands_on(movers[partner], home));
        REQUIRE(arrives(simulation, broken, goal));
        CHECK(arrives(simulation, partner, home));
        const double arrived = simulation.time();
        while (movers[broken].destination == goal && simulation.time() < arrived + 10)
            simulation.tick();
        CHECK(movers[broken].destination != goal);
        CHECK(movers[partner].destination != home);
        CHECK(simulation.shuttle().contains(broken));
        CHECK(simulation.shuttle().contains(partner));
        CHECK(simulation.motion().collisions() == 0);
    }
}

namespace {
constexpr Vec2 before_the_bay{700, 300}, in_the_bay{700, 500};
using Ends = std::array<Vec2, 2>;

Blueprint lane_with_a_bay(const std::vector<Ends> &shuttles, std::vector<Vec2> parked) {
    Blueprint floor;
    floor.name = "a one-cell lane with a bay below its middle";
    floor.dimension = {1400, 600};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.zones = {{"north", {0, 0}, {1400, 200}},
                   {"southwest", {0, 400}, {600, 200}},
                   {"southeast", {800, 400}, {600, 200}}};
    std::vector<Vec2> centers;
    for (const auto &ends : shuttles)
        centers.push_back(ends[0]);
    centers.insert(centers.end(), parked.begin(), parked.end());
    for (std::size_t i = 0; i < centers.size(); ++i)
        floor.movers.push_back(
            {std::to_string(i), Model::apm4220, centers[i] - mover_spec(Model::apm4220).dimension / 2});
    return floor;
}

class LaneShuttles {
  public:
    LaneShuttles(const MotionSettings &motion, std::vector<Ends> ends, std::vector<Vec2> parked = {})
        : simulation(lane_with_a_bay(ends, std::move(parked))), ends_(std::move(ends)) {
        simulation.set_workload(false);
        simulation.configure_motion(motion);
        for (std::size_t i = 0; i < ends_.size(); ++i)
            REQUIRE(simulation.shuttle(i, ends_[i][1]));
        simulation.run();
    }

    void tick() {
        const auto before = simulation.fleet().movers;
        simulation.tick();
        std::size_t there = 0, leave = 0;
        for (std::size_t i = 0; i < ends_.size(); ++i) {
            there += stands_on(before[i], end(i)) ? 1U : 0U;
            leave += drives_to(i, ends_[i][1 - heading_]) ? 1U : 0U;
        }
        const bool all_there = there == ends_.size(), all_leave = leave == ends_.size();
        turns_from_its_ends &= leave == 0 || (all_leave && all_there);
        if (!all_there)
            last_away_ = simulation.ticks();
        if (!all_leave)
            return;
        pauses.push_back(simulation.ticks() - last_away_);
        heading_ = 1 - heading_;
    }

    template <class Reached> bool runs_until(Reached reached, double seconds = 20) {
        for (const double until = simulation.time() + seconds; !reached(); tick())
            if (simulation.time() >= until)
                return false;
        return true;
    }
    void run(double seconds) {
        runs_until([] { return false; }, seconds);
    }
    bool turns_again(std::size_t times) {
        const std::size_t goal = pauses.size() + times;
        return runs_until([&] { return pauses.size() >= goal; }, 20 * double(times));
    }

    const Mover &mover(std::size_t index) const { return simulation.fleet().movers[index]; }
    Vec2 end(std::size_t index) const { return ends_[index][heading_]; }
    bool at_its_end(std::size_t index) const { return stands_on(mover(index), end(index)); }
    bool makes_way(std::size_t index) const { return mover(index).goal_source == GoalKind::making_way; }
    bool stands_aside(std::size_t index) const {
        return makes_way(index) && !mover(index).moving() && !at_its_end(index);
    }
    bool all_shuttle() const {
        for (std::size_t i = 0; i < ends_.size(); ++i)
            if (!simulation.shuttle().contains(i))
                return false;
        return true;
    }

    Simulation simulation;
    std::vector<std::uint64_t> pauses;
    bool turns_from_its_ends{true};

  private:
    bool drives_to(std::size_t index, Vec2 place) const {
        return mover(index).moving() && mover(index).goal_source == GoalKind::manual &&
               kinetra::distance(mover(index).destination, place) < 1;
    }

    std::vector<Ends> ends_;
    std::size_t heading_{1};
    std::uint64_t last_away_{};
};

const Ends through_the_lane{Vec2{1300, 300}, Vec2{500, 300}};

MotionSettings make_way_alone() {
    auto motion = plain_reciprocal(false);
    motion.heatmap = false;
    motion.make_way = true;
    return motion;
}

struct WayToMakeWay {
    std::string_view name;
    MotionSettings motion;
};
std::vector<WayToMakeWay> on_the_graph() {
    return {{"wait-for graph", on_graph(plain_reciprocal(true))},
            {"path planning", with_planning(true, false)},
            {"reservations", with_planning(true, true)}};
}
std::vector<WayToMakeWay> every_way() {
    auto ways = on_the_graph();
    ways.push_back({"make way", make_way_alone()});
    ways.push_back({"no path planning", with_planning(false, false)});
    return ways;
}

LaneShuttles waiting_at_home_in_the_lane(const MotionSettings &motion) {
    LaneShuttles lane(motion, {{before_the_bay, Vec2{900, 300}}, {Vec2{100, 300}, Vec2{300, 300}}},
                      {Vec2{1300, 300}});
    REQUIRE(lane.turns_again(1));
    lane.simulation.toggle_mover(1);
    REQUIRE(lane.runs_until([&] { return lane.at_its_end(0); }));
    REQUIRE(lane.simulation.move_to(2, {500, 300}));
    return lane;
}
}

TEST_CASE("a shuttle at home makes way for a mover that is no shuttle, and turns only once it is back and "
          "its partner is home") {
    for (const auto &[name, motion] : every_way()) {
        CAPTURE(name);
        auto lane = waiting_at_home_in_the_lane(motion);
        CHECK(lane.runs_until([&] { return lane.makes_way(0); }));
        CHECK(lane.runs_until([&] { return stands_on(lane.mover(2), {500, 300}); }));
        CHECK(lane.runs_until([&] { return lane.at_its_end(0); }));
        lane.run(5);
        CHECK(lane.at_its_end(0));
        CHECK(lane.pauses.size() == 1);
        lane.simulation.toggle_mover(1);
        CHECK(lane.turns_again(2));
        CHECK(lane.turns_from_its_ends);
        CHECK_FALSE(lane.simulation.shuttle().contains(2));
        CHECK(lane.simulation.motion().collisions() == 0);
    }
}

TEST_CASE("without make way and without the wait-for graph a shuttle at home stays where it waits") {
    for (const bool guaranteed : {false, true}) {
        CAPTURE(guaranteed);
        auto lane = waiting_at_home_in_the_lane(plain_reciprocal(guaranteed));
        for (int i = 0; i < 1000; ++i) {
            lane.tick();
            REQUIRE(lane.mover(0).body.position == before_the_bay);
        }
        CHECK(lane.mover(2).moving());
    }
}

TEST_CASE("shuttles of which one is in the lane of another turn all at once, two seconds after the last is "
          "back at its end") {
    const Ends out_of_the_lane{before_the_bay, in_the_bay}, into_the_lane{in_the_bay, before_the_bay};
    const Ends beside{Vec2{100, 300}, Vec2{300, 300}};
    const auto turn_together = [](const MotionSettings &motion, const std::vector<Ends> &ends) {
        CAPTURE(ends.size());
        LaneShuttles lane(motion, ends);
        CHECK(lane.turns_again(4));
        for (const auto pause : lane.pauses)
            CHECK(pause == 400);
        CHECK(lane.turns_from_its_ends);
        CHECK(lane.all_shuttle());
        CHECK(lane.simulation.motion().collisions() == 0);
    };
    for (const auto &[name, motion] : every_way()) {
        CAPTURE(name);
        turn_together(motion, {out_of_the_lane, through_the_lane});
        turn_together(motion, {out_of_the_lane, through_the_lane, beside});
    }
    turn_together(with_planning(true, true), {into_the_lane, {through_the_lane[1], through_the_lane[0]}});
}

TEST_CASE("shuttles go on turning when one breaks down or every remedy goes off while one stands aside") {
    enum class Trouble { it_breaks_down, its_partner_breaks_down, remedies_off };
    for (const auto &[name, motion] : on_the_graph()) {
        CAPTURE(name);
        LaneShuttles aside(motion, {{before_the_bay, in_the_bay}, through_the_lane});
        REQUIRE(aside.runs_until([&] { return aside.stands_aside(0); }, 40));
        for (const auto trouble :
             {Trouble::it_breaks_down, Trouble::its_partner_breaks_down, Trouble::remedies_off}) {
            CAPTURE(static_cast<int>(trouble));
            auto lane = aside;
            if (trouble == Trouble::remedies_off) {
                lane.simulation.configure_motion(plain_reciprocal(false));
                CHECK(lane.runs_until([&] { return lane.at_its_end(0); }));
                lane.simulation.configure_motion(motion);
            } else {
                const std::size_t broken = trouble == Trouble::it_breaks_down ? 0 : 1;
                lane.simulation.toggle_mover(broken);
                lane.run(5);
                lane.simulation.toggle_mover(broken);
            }
            CHECK(lane.turns_again(2));
            CHECK(lane.turns_from_its_ends);
            CHECK(lane.all_shuttle());
        }
    }
}

TEST_CASE("a goal by hand takes a shuttle that stands aside out of the shuttle, and its partner turns "
          "without it") {
    const Vec2 goal{100, 300};
    for (const auto &[name, motion] : on_the_graph()) {
        CAPTURE(name);
        LaneShuttles lane(motion, {{before_the_bay, in_the_bay}, through_the_lane});
        REQUIRE(lane.runs_until([&] { return lane.stands_aside(0); }, 40));
        const Vec2 home = lane.end(1);
        REQUIRE(lane.simulation.move_to(0, goal));
        CHECK_FALSE(lane.simulation.shuttle().contains(0));
        CHECK(lane.runs_until([&] { return stands_on(lane.mover(0), goal); }));
        CHECK(lane.runs_until([&] {
            return lane.mover(1).moving() && kinetra::distance(lane.mover(1).destination, home) > 1;
        }));
        lane.run(5);
        CHECK(stands_on(lane.mover(0), goal));
    }
}

TEST_CASE("a shuttle that its broken-down partner keeps from its far end turns only once it is back there") {
    LaneShuttles lane(with_planning(true, true),
                      {{in_the_bay, before_the_bay}, {through_the_lane[1], through_the_lane[0]}});
    REQUIRE(lane.runs_until([&] { return lane.makes_way(0); }));
    REQUIRE(lane.runs_until([&] { return lane.mover(1).body.position.x > before_the_bay.x; }));
    lane.simulation.toggle_mover(1);
    lane.run(12);
    lane.simulation.toggle_mover(1);
    CHECK(lane.turns_again(1));
    CHECK(lane.turns_from_its_ends);
}

TEST_CASE("two shuttles that pass each other at a bay go on turning, whatever plans them") {
    for (const auto &[name, motion] : on_the_graph()) {
        CAPTURE(name);
        LaneShuttles lane(motion, {{Vec2{300, 300}, Vec2{1100, 300}}, {before_the_bay, Vec2{300, 300}}});
        CHECK(lane.turns_again(4));
        CHECK(lane.turns_from_its_ends);
        CHECK(lane.all_shuttle());
        CHECK(lane.simulation.motion().collisions() == 0);
    }
}

TEST_CASE("a mover sent by hand to the place where a shuttle waits leaves the shuttle turning, with parking "
          "by demand and without") {
    for (const bool demand : {true, false})
        for (const bool partner_breaks_down : {false, true}) {
            CAPTURE(demand);
            CAPTURE(partner_breaks_down);
            auto motion = with_planning(true, true);
            motion.planning.demand_parking = demand;
            LaneShuttles lane(motion, {{before_the_bay, Vec2{900, 300}}, {Vec2{100, 300}, Vec2{300, 300}}},
                              {Vec2{1300, 300}});
            REQUIRE(lane.turns_again(1));
            if (partner_breaks_down)
                lane.simulation.toggle_mover(1);
            REQUIRE(lane.runs_until([&] { return lane.at_its_end(0); }));
            REQUIRE(lane.simulation.move_to(2, before_the_bay));
            if (partner_breaks_down) {
                lane.run(10);
                lane.simulation.toggle_mover(1);
            }
            CHECK(lane.turns_again(4));
            CHECK(lane.turns_from_its_ends);
            CHECK(lane.all_shuttle());
            CHECK(lane.simulation.motion().collisions() == 0);
        }
}

TEST_CASE("a shuttle that gave up on its way to its far end goes on from a snapshot as the run does" *
          doctest::test_suite("long")) {
    LaneShuttles lane(with_planning(true, true),
                      {{in_the_bay, before_the_bay}, {through_the_lane[1], through_the_lane[0]}});
    REQUIRE(lane.runs_until([&] { return lane.makes_way(0); }));
    REQUIRE(lane.runs_until([&] { return lane.mover(1).body.position.x > before_the_bay.x; }));
    lane.simulation.toggle_mover(1);
    const double repaired = lane.simulation.time() + 12;
    std::size_t gave_up = 0;
    CHECK(lane.runs_until(
        [&] {
            if (!lane.mover(1).operator_held && !lane.pauses.empty())
                return true;
            if (lane.mover(1).operator_held && lane.simulation.time() >= repaired)
                lane.simulation.toggle_mover(1);
            const auto text = stored(lane.simulation);
            std::istringstream in(text);
            REQUIRE(stored(Simulation::restored(in)) == text);
            const bool on_its_way_again = !lane.makes_way(0) && !lane.at_its_end(0);
            if (on_its_way_again && gave_up++ % 50 == 0)
                goes_on_after_a_snapshot(lane.simulation);
            return false;
        },
        40));
    CHECK(gave_up > 0);
    CHECK(lane.turns_from_its_ends);
    CHECK(lane.all_shuttle());
}
