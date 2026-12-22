#include "demo/input/picking.h"

#include <kinetra/simulation/math3.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <vector>

namespace demo {
using namespace kinetra;

float height_of(const Body &body, bool is_player) {
    if (is_player)
        return solid_height::player;
    switch (body.motion) {
    case Motion::fixed:
        return solid_height::fixed;
    case Motion::controlled:
        return solid_height::agent;
    case Motion::dynamic:
        break;
    }
    return solid_height::loose;
}

Aabb visible_floor(const SceneCamera &eye) {
    const Vec2 window = eye.camera().viewport;
    const auto seen_at = [&](Vec2 pixel) {
        const Vec2 point = eye.ground(pixel);
        return Aabb{point, point};
    };
    const Aabb floor = seen_at({})
                           .merged(seen_at({window.x, 0}))
                           .merged(seen_at({0, window.y}))
                           .merged(seen_at(window))
                           .expanded({solid_height::player, solid_height::player});
    const Vec2 reach{farthest_floor, farthest_floor};
    const Vec2 nearest = eye.camera().position - reach, farthest = eye.camera().position + reach;
    return {{std::max(floor.min.x, nearest.x), std::max(floor.min.y, nearest.y)},
            {std::min(floor.max.x, farthest.x), std::min(floor.max.y, farthest.y)}};
}

std::optional<std::size_t> picked_agent(const Simulation &simulation, const SceneCamera &eye, Vec2 pixel) {
    struct Candidate {
        std::size_t agent;
        float depth;
    };
    const auto agents = simulation.population().agents();
    const auto body_of = [&](std::size_t agent) -> const Body & {
        return simulation.bodies().body(agents[agent].body());
    };
    std::vector<Candidate> candidates;
    for (std::size_t i = 0; i < agents.size(); ++i)
        if (agents[i].active())
            candidates.push_back({i, eye.depth(at_height(body_of(i).position, 0))});
    std::ranges::stable_sort(candidates, {}, &Candidate::depth);
    std::vector<ui::Rect> boxes;
    boxes.reserve(candidates.size());
    for (const auto &candidate : candidates) {
        const Body &body = body_of(candidate.agent);
        boxes.push_back(screen_bounds(eye, bounds(body), 0, height_of(body, false)).value_or(ui::Rect{}));
    }
    const auto hit = ui::touch_hit(boxes, pixel, 2 * Selection::reach * eye.camera().pixels_per_unit);
    return hit ? std::optional(candidates[*hit].agent) : std::nullopt;
}

}
