#include "demo/world/showcase_runner.h"

#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace demo {
using kinetra::Vec2;

void ShowcaseRunner::start(Showcase showcase, std::span<Agent> agents, PassingAdapter &passing,
                           std::size_t undirected) {
    if (showcase.agent_count() + undirected != agents.size())
        throw std::invalid_argument("A showcase needs exactly one entry per agent it directs");
    showcase_ = std::move(showcase);
    for (auto &agent : agents.first(showcase_->agent_count()))
        agent.hold_on_arrival();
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
    const auto agents = tick.agents.first(showcase_->agent_count());
    SlotKeeping keeping;
    std::vector<Vec2> positions;
    if (tick.tuning.paths.slot_assignment) {
        for (const auto &agent : agents)
            positions.push_back(tick.bodies.body(agent.body()).position);
        keeping = {.assign = true, .track = tick.reciprocal_avoidance, .positions = positions};
    }
    advance(tick.dt, tick.agents, tick.passing, keeping);
    if (!keeping.track)
        return;
    tick.slot_velocities.assign(agents.size(), std::nullopt);
    for (std::size_t i = 0; i < agents.size(); ++i) {
        Agent &agent = agents[i];
        tick.slot_velocities[i] =
            showcase_->tracking_velocity(i, agent, positions[i], tick.tuning.motion.max_speed);
        if (tick.slot_velocities[i])
            agent.hold_at(showcase_->slot_position(i));
    }
}

void ShowcaseRunner::advance(float dt, std::span<Agent> agents, PassingAdapter &passing,
                             const SlotKeeping &keeping) {
    const auto directed = agents.first(showcase_->agent_count());
    for (const auto index : showcase_->update(dt, directed, keeping))
        passing.cancel(directed[index].body(), agents);
}
}
