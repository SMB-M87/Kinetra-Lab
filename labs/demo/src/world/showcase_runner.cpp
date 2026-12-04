#include "demo/world/showcase_runner.h"

#include <stdexcept>
#include <utility>

namespace demo {

void ShowcaseRunner::start(Showcase showcase, std::span<Agent> agents, PassingAdapter &passing) {
    if (showcase.agent_count() != agents.size())
        throw std::invalid_argument("A showcase needs exactly one entry per agent of the simulation");
    showcase_ = std::move(showcase);
    for (auto &agent : agents)
        agent.hold_on_arrival();
    // Start the first legs now, so the goals show before the first tick.
    advance(0, agents, passing);
}

void ShowcaseRunner::release(std::size_t index) {
    if (showcase_)
        showcase_->release(index);
}

void ShowcaseRunner::run(TickContext &tick) {
    tick.passing.clear_events();
    if (showcase_)
        advance(tick.dt, tick.agents, tick.passing, tick.tuning.motion.numerics);
}

void ShowcaseRunner::advance(float dt, std::span<Agent> agents, PassingAdapter &passing,
                             const NumericsSettings &numerics) {
    // A new goal ends the passing plan agreed for the old one, as a user's command does.
    for (const auto index : showcase_->update(dt, agents, numerics))
        passing.cancel(agents[index].body(), agents);
}
} // namespace demo
