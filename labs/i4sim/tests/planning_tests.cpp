#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/wait_graph.h"
#include "i4sim/simulation/flow_metrics.h"
#include "i4sim/simulation/planning_metrics.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/showcase.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <vector>

using namespace i4sim;

namespace {
using Cycles = std::vector<std::vector<std::size_t>>;

MotionSettings reciprocal(bool guaranteed) {
    MotionSettings motion;
    motion.profile = SteeringProfile::reciprocal;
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
        auto motion = reciprocal(true);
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
    auto motion = reciprocal(true);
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
