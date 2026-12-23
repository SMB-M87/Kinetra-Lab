#include "demo/world/scene_layout.h"

#include <stdexcept>
#include <type_traits>
#include <variant>

namespace demo {

kinetra::Body agent_body(kinetra::Vec2 at, float radius) {
    kinetra::Body body;
    body.motion = kinetra::Motion::controlled;
    body.position = at;
    body.radius = radius;
    body.friction = 0;
    return body;
}

Showcase build_showcase(const ScriptPlan &plan, std::size_t agents, std::uint32_t seed) {
    return std::visit(
        [&](const auto &script) {
            using Plan = std::decay_t<decltype(script)>;
            if constexpr (std::is_same_v<Plan, ShuttlePlan>) {
                if (script.stops.size() != agents)
                    throw std::invalid_argument("A shuttle needs the stops of every agent");
                return Showcase::shuttle(script.stops, script.turn, script.pause);
            } else if constexpr (std::is_same_v<Plan, RoamPlan>) {
                return Showcase::roam(agents, script.area, script.pause, seed);
            } else {
                if (script.slots.size() != agents)
                    throw std::invalid_argument("A follow script needs a slot for every agent");
                return Showcase::follow(script.lures, script.slots, script.rotate);
            }
        },
        plan);
}

}
