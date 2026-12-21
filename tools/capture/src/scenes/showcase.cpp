#include "capture/scenes/showcase.h"

#include "capture/stage.h"

#include "i4sim/blueprint/scenario.h"
#include "i4sim/controller.h"

#include <kinetra/view/synthetic_input.h>

#include <algorithm>
#include <stdexcept>
#include <string>

namespace capture {
namespace {
constexpr double longest_cycle_seconds = 120;
}

int showcase_cycle_steps(const std::filesystem::path &blueprint) {
    const auto scenario = i4sim::load_scenario(blueprint);
    if (!scenario || scenario->repeat == i4sim::ScenarioRepeat::none)
        throw std::invalid_argument(blueprint.string() + " has no repeating scenario");
    const int departures_per_cycle = scenario->repeat == i4sim::ScenarioRepeat::shuttle ? 2 : 1;

    i4sim::FactoryController controller(capture_seed, false, i4sim_updates_per_second);
    if (!controller.load(blueprint))
        throw std::runtime_error(controller.message());
    kinetra::Camera2D camera;
    const auto advance = [&](const kinetra::Input &input) {
        controller.run_frame(Stage::step_seconds, input, camera,
                             {.pointer_captured = false, .debug_mode = true});
    };
    kinetra::SyntheticInput idle;
    advance(idle.next_frame());

    bool standing = false;
    int departures = 0;
    const auto longest = static_cast<int>(longest_cycle_seconds / Stage::step_seconds);
    for (int step = 0; step < longest; ++step) {
        advance(idle.next_frame());
        const auto &movers = controller.simulation().fleet().movers;
        const bool moving =
            std::any_of(movers.begin(), movers.end(), [](const auto &mover) { return mover.moving(); });
        if (standing && moving && ++departures == departures_per_cycle)
            return step;
        standing = !moving;
    }
    throw std::runtime_error(blueprint.string() + " does not complete a cycle within " +
                             std::to_string(static_cast<int>(longest_cycle_seconds)) + " seconds");
}
}
