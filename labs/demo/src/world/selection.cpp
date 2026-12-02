#include "demo/world/selection.h"

namespace demo {
using namespace kinetra;

bool Selection::pick(std::span<const Agent> agents, const BodyStore &bodies, Vec2 point) {
    for (const auto &agent : agents)
        if (agent.active() && length(bodies.body(agent.body_id()).position - point) < 1.f) {
            home_ = agent.home();
            return true;
        }
    return false;
}

std::optional<std::size_t> Selection::index(std::span<const Agent> agents) const {
    if (home_)
        for (std::size_t i = 0; i < agents.size(); ++i)
            if (length(agents[i].home() - *home_) < 0.001f)
                return i;
    return std::nullopt;
}
} // namespace demo
