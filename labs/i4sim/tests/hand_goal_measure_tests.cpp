#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/flow_metrics.h"
#include "i4sim/simulation/planning_metrics.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/new_default.h"
#include "i4sim/testing/showcase.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <random>

using namespace i4sim;
using kinetra::Vec2;

namespace {
constexpr std::uint32_t first_seed = 121, last_seed = 160;
constexpr std::uint64_t products_of_main_at_83291b774 = 802;

void send_two_idle_movers(Simulation &simulation, std::mt19937 &random) {
    const Vec2 floor = simulation.blueprint().dimension;
    int sent = 0;
    for (int tried = 0; tried < 50 && sent < 2; ++tried) {
        const std::size_t mover = random() % simulation.fleet().movers.size();
        if (simulation.fleet().movers[mover].product)
            continue;
        const auto x = float(random() % unsigned(floor.x)), y = float(random() % unsigned(floor.y));
        sent += bool(simulation.move_to(mover, {x, y}));
    }
}
}

TEST_CASE("goals by hand over 40 seeds: at most 15 in 100 runs with a standstill over a minute, "
          "and 3 in 100 more products than main made") {
    const auto floor = load_blueprint(test::blueprint_directory() / "1680x960+.json");
    std::uint64_t products = 0;
    int runs = 0, runs_over_a_minute = 0;
    for (std::uint32_t seed = first_seed; seed <= last_seed; ++seed) {
        CAPTURE(seed);
        Simulation simulation(floor, seed);
        simulation.configure_motion(test::new_default());
        simulation.run();
        std::mt19937 random(seed);
        FlowMetrics flow;
        PlanningMetrics planning;
        planning.start(simulation, flow.windows());
        while (simulation.time() < 300) {
            if (simulation.ticks() % 6000 == 3000)
                send_two_idle_movers(simulation, random);
            simulation.tick();
            flow.observe(simulation);
            planning.observe(simulation, flow.windows());
        }
        CHECK(simulation.motion().collisions() == 0);
        CHECK(simulation.motion().contact_ticks() == 0);
        ++runs;
        runs_over_a_minute += planning.longest_standstill() > 60;
        products += simulation.production().completed();
    }
    CAPTURE(runs_over_a_minute);
    CAPTURE(products);
    CHECK(100 * runs_over_a_minute <= 15 * runs);
    CHECK(100 * products >= 103 * products_of_main_at_83291b774);
}
