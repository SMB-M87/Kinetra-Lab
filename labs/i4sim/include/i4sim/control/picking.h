#pragma once
#include "i4sim/simulation/disruption.h"
#include "i4sim/simulation/simulation.h"

#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/layout.h>

#include <array>
#include <cstddef>
#include <optional>

namespace i4sim {

namespace solid_share {
inline constexpr float mover = 0.1f, product = 0.15f, blocked_cell = 0.2f, barrier = 0.25f, producer = 0.4f;
}

float solid_height(const Blueprint &blueprint, float share);

inline constexpr float barrier_pixels = 10;
struct Barrier {
    Vec2 from, to;
};
std::array<Barrier, 2> aisle_barriers(const detail::FloorPlan &floor, int origin);

struct PickedTarget {
    DisruptionKind kind;
    std::size_t index;
};

kinetra::ui::Rect target_screen_box(const Simulation &simulation, const kinetra::SceneCamera &eye,
                                    DisruptionKind kind, std::size_t target);
kinetra::ui::Rect target_screen_box(const Simulation &simulation, const kinetra::Camera2D &camera,
                                    DisruptionKind kind, std::size_t target);

std::optional<PickedTarget> picked_target(const Simulation &simulation, const kinetra::SceneCamera &eye,
                                          Vec2 at, float minimum_pixels);

Vec2 pointed_floor(const Simulation &simulation, const kinetra::SceneCamera &eye, Vec2 at);

}
