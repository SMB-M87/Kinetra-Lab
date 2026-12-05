#include "demo/world/showcase_runner.h"

#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace demo {
using kinetra::Vec2;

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
    if (!showcase_)
        return;
    // Slot assignment (#247, step 12): the script reads where the agents stand, and with
    // reciprocal avoidance, whose preferred velocity a slot's velocity can be, they track their
    // slots by velocity; legacy steering seeks a point, so its agents keep their legs.
    SlotKeeping keeping;
    std::vector<Vec2> positions;
    if (tick.tuning.paths.slot_assignment) {
        for (const auto &agent : tick.agents)
            positions.push_back(tick.bodies.body(agent.body()).position);
        keeping = {.assign = true, .track = tick.reciprocal_avoidance, .positions = positions};
    }
    advance(tick.dt, tick.agents, tick.passing, keeping);
    if (!keeping.track)
        return;
    tick.slot_velocities.assign(tick.agents.size(), std::nullopt);
    for (std::size_t i = 0; i < tick.agents.size(); ++i) {
        Agent &agent = tick.agents[i];
        tick.slot_velocities[i] =
            showcase_->tracking_velocity(i, agent, positions[i], tick.tuning.motion.max_speed);
        // The agent holds at its slot, so its goal, its target and a switch turned off follow it.
        if (tick.slot_velocities[i])
            agent.hold_at(showcase_->slot_position(i));
    }
}

void ShowcaseRunner::advance(float dt, std::span<Agent> agents, PassingAdapter &passing,
                             const SlotKeeping &keeping) {
    // A new goal ends the passing plan agreed for the old one, as a user's command does.
    for (const auto index : showcase_->update(dt, agents, keeping))
        passing.cancel(agents[index].body(), agents);
}
} // namespace demo
