#include "demo/world/scene_layout.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <type_traits>
#include <variant>
#include <vector>

namespace demo {

kinetra::Body agent_body(kinetra::Vec2 at, float radius) {
    kinetra::Body body;
    body.motion = kinetra::Motion::controlled;
    body.position = at;
    body.radius = radius;
    body.friction = 0;
    return body;
}

kinetra::Body player_body(kinetra::Vec2 at) {
    auto player = kinetra::box_body(at, {0.65f, 0.4f}, kinetra::Motion::controlled);
    player.friction = 0;
    return player;
}

namespace {
constexpr std::size_t field_walls = 4;
}

std::vector<kinetra::Body> scene_walls(const SceneLayout &layout) {
    using kinetra::box_body;
    using kinetra::circle_body;
    constexpr auto fixed = kinetra::Motion::fixed;
    std::vector walls{box_body({0, -14.5f}, {23, 0.5f}, fixed), box_body({0, 14.5f}, {23, 0.5f}, fixed),
                      box_body({-22.5f, 0}, {0.5f, 14}, fixed), box_body({22.5f, 0}, {0.5f, 14}, fixed)};
    for (const auto &wall : layout.walls)
        walls.push_back(wall.shape == Wall::Shape::box ? box_body(wall.center, wall.half_size, fixed)
                                                       : circle_body(wall.center, wall.radius, fixed));
    if (layout.props) {
        auto left = box_body({-8, 1}, {5, 0.5f}, fixed);
        left.angle = -0.22f;
        auto right = box_body({8, -3}, {5, 0.5f}, fixed);
        right.angle = 0.22f;
        walls.insert(walls.end(), {left, right});
    }
    return walls;
}

std::vector<kinetra::Body> scene_props(const SceneLayout &layout) {
    std::vector<kinetra::Body> props;
    if (!layout.props)
        return props;
    for (int i = 0; i < 6; ++i) {
        const kinetra::Vec2 position{-12.f + 4.8f * static_cast<float>(i), 6.f + static_cast<float>(i % 3)};
        auto prop = kinetra::box_body(position, {0.8f, 0.65f}, kinetra::Motion::dynamic);
        if (i % 3 == 0) {
            prop.shape = kinetra::Shape::circle;
            prop.radius = 0.85f;
        } else if (i % 3 == 2) {
            prop = kinetra::regular_polygon(5, 0.95f);
            prop.position = position;
        }
        prop.restitution = 0.65f;
        prop.angular_velocity = 0.5f;
        props.push_back(prop);
    }
    return props;
}

std::vector<Door> scene_doors(const SceneLayout &layout) {
    const auto opens = [&](const Wall &wall) {
        return std::ranges::any_of(
            layout.rules, [&](const RulePlan &rule) { return rule.open && rule.open->wall == wall.name; });
    };
    const auto walls = scene_walls(layout);
    std::vector<Door> doors;
    for (std::size_t i = 0; i < layout.walls.size(); ++i)
        if (const auto &wall = layout.walls[i]; opens(wall))
            doors.push_back({.name = wall.name, .wall = field_walls + i, .body = walls[field_walls + i]});
    return doors;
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
