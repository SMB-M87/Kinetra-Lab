#pragma once

#include <kinetra/runtime/engine.h>
#include <kinetra/view/scene_camera.h>

#include <cstddef>
#include <span>
#include <vector>

namespace dotio {
class Simulation;

struct PlanStop {
    kinetra::Vec2 at;
    std::size_t first_round{}, last_round{};

    friend bool operator==(const PlanStop &, const PlanStop &) = default;
};

struct PlanTrack {
    kinetra::Vec2 body;
    float radius{}, height{};
    bool player{};
    std::vector<PlanStop> stops;
    std::size_t goal{};
    std::size_t holds_until{};
};

std::vector<PlanTrack> plan_tracks(Simulation &world);

void draw_plan_lines(kinetra::Runtime &runtime, std::span<const PlanTrack> tracks);
void draw_plan_rings(kinetra::Runtime &runtime, std::span<const PlanTrack> tracks);
void draw_plan_rounds(kinetra::Runtime &runtime, const kinetra::SceneCamera &eye,
                      std::span<const PlanTrack> tracks);
}
