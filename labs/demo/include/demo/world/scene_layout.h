#pragma once

#include "demo/scenario.h"
#include "demo/world/showcase.h"
#include "demo/world/showcase_scripts.h"
#include "demo/world/tuning.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

namespace demo {

struct Wall {
    enum class Shape : std::uint8_t { box, circle };

    Shape shape{Shape::box};
    kinetra::Vec2 center{};
    kinetra::Vec2 half_size{};
    float radius{};

    static Wall box(kinetra::Vec2 at, kinetra::Vec2 half) { return {Shape::box, at, half, 0}; }
    static Wall circle(kinetra::Vec2 at, float size) { return {Shape::circle, at, {}, size}; }

    bool operator==(const Wall &) const = default;
};

struct ShuttlePlan {
    std::vector<std::vector<kinetra::Vec2>> stops;
    Turn turn{Turn::together};
    float pause{};
};

struct RoamPlan {
    kinetra::Aabb area{};
    float pause{};
};

struct FollowPlan {
    std::vector<Lure> lures;
    std::vector<Slot> slots;
    bool rotate{};
};

using ScriptPlan = std::variant<ShuttlePlan, RoamPlan, FollowPlan>;

struct EnterPlan {
    std::size_t agents{};
    kinetra::Aabb area{};
    std::vector<kinetra::Vec2> stops{};
    bool leave{true};
};

struct RulePlan {
    float at{};
    float every{};
    std::uint64_t times{};
    EnterPlan enter{};
};

struct SceneLayout {
    std::vector<Wall> walls;
    kinetra::Vec2 player{-20, -12};
    std::vector<kinetra::Vec2> homes;
    float radius{0.55f};
    bool props{};
    std::optional<ScriptPlan> script;
    std::vector<RulePlan> rules;
};

kinetra::Body agent_body(kinetra::Vec2 at, float radius);

std::vector<kinetra::Body> scene_walls(const SceneLayout &layout);

Showcase build_showcase(const ScriptPlan &plan, std::size_t agents, std::uint32_t seed);

SceneLayout builtin_layout(Scenario scenario, const GeometrySettings &geometry = {});

}
