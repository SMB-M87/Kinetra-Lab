#pragma once

#include "demo/scenario.h"
#include "demo/world/showcase.h"
#include "demo/world/showcase_scripts.h"

#include <kinetra/simulation/math.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

namespace demo {

/// A fixed wall of a scene besides its frame: a box with `half_size`, or a circle with
/// `radius`, around `center`, in world units.
struct Wall {
    /// The two shapes a wall takes.
    enum class Shape : std::uint8_t { box, circle };

    Shape shape{Shape::box};
    kinetra::Vec2 center{};
    /// Half the width and the height of a box; unused for a circle.
    kinetra::Vec2 half_size{};
    /// Radius of a circle; unused for a box.
    float radius{};

    /// A box of half size `half` around `at`.
    static Wall box(kinetra::Vec2 at, kinetra::Vec2 half) { return {Shape::box, at, half, 0}; }
    /// A circle of radius `size` around `at`.
    static Wall circle(kinetra::Vec2 at, float size) { return {Shape::circle, at, {}, size}; }

    bool operator==(const Wall &) const = default;
};

/// The arguments of Showcase::shuttle(), as data: agent i cycles through `stops[i]`.
struct ShuttlePlan {
    std::vector<std::vector<kinetra::Vec2>> stops;
    Turn turn{Turn::together};
    /// Seconds each agent waits at a stop.
    float pause{};
};

/// The arguments of Showcase::roam(), as data, without the seed and the number of agents: the
/// points come from the run's seed, and every agent of the scene roams.
struct RoamPlan {
    kinetra::Aabb area{};
    /// Seconds each agent holds at a point.
    float pause{};
};

/// The arguments of Showcase::follow(), as data: agent i follows `slots[i]` of `lures`.
struct FollowPlan {
    std::vector<Lure> lures;
    std::vector<Slot> slots;
    /// Whether the slots turn with their lure's heading, as in a formation.
    bool rotate{};
};

/// The script that moves the agents of a scene: one of the three a Showcase runs.
using ScriptPlan = std::variant<ShuttlePlan, RoamPlan, FollowPlan>;

/// What an authored scene places inside its frame, as data: the walls, the player's start, the
/// agents' homes and size, and the script that moves them. A built-in scene is one value of it
/// (builtin_layout()); a scene file is another (#502). Agent i starts at `homes[i]` and is agent
/// i of the script. Positions are world units inside the scene's field, Simulation's
/// scenario_area.
struct SceneLayout {
    std::vector<Wall> walls;
    kinetra::Vec2 player{-20, -12};
    std::vector<kinetra::Vec2> homes;
    /// Radius of every agent.
    float radius{0.55f};
    /// Whether the scene holds GRAVITY's slanted platforms and falling shapes.
    bool props{};
    /// The script; none leaves the agents to the player.
    std::optional<ScriptPlan> script;
};

/// The Showcase that runs `plan` for `agents` agents; a roam script draws its points from
/// `seed`. Throws std::invalid_argument when a shuttle's stops or a follow script's slots are
/// not one per agent, and what the Showcase's factory throws for the plan.
Showcase build_showcase(const ScriptPlan &plan, std::size_t agents, std::uint32_t seed);

/// The layout of built-in scene `scenario`, the same for every seed: the maze, the sampled
/// loops and the follow scenes' homes at their first slots are computed here, so the layout
/// holds explicit points. Throws std::invalid_argument for Scenario::terrain, which has no
/// fixed layout.
SceneLayout builtin_layout(Scenario scenario);

} // namespace demo
