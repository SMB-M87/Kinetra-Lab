#include "i4sim/control/picking.h"

#include <kinetra/simulation/math3.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace i4sim {
namespace {
using kinetra::Aabb;
using kinetra::SceneCamera;
namespace ui = kinetra::ui;

Aabb mirrored(Aabb box) {
    return {{box.min.x, -box.max.y}, {box.max.x, -box.min.y}};
}

Aabb around(Vec2 center, Vec2 half) {
    return {center - half, center + half};
}

ui::Rect solid_box(const SceneCamera &eye, Aabb footprint, float height) {
    if (const auto drawn = kinetra::screen_bounds(eye, mirrored(footprint), 0, height))
        return *drawn;
    const auto &camera = eye.camera();
    const float across = camera.world_to_screen(kinetra::flip_y(footprint.center())).x;
    return {{across, camera.viewport.y}, {}};
}

float floor_depth(const SceneCamera &eye, Vec2 position) {
    return eye.depth(kinetra::at_height(kinetra::flip_y(position), 0));
}

Aabb producer_footprint(const Simulation &simulation, std::size_t index) {
    const auto cell = simulation.blueprint().cell_size;
    const float half = std::max(cell.x, cell.y) / 2;
    return around(simulation.production().producers().at(index).definition.position, {half, half});
}

ui::Rect mover_box(const Simulation &simulation, const SceneCamera &eye, std::size_t index) {
    return solid_box(eye, bounds(simulation.fleet().movers.at(index).body),
                     solid_height(simulation.blueprint(), solid_share::mover));
}
}

float solid_height(const Blueprint &blueprint, float share) {
    return share * std::min(blueprint.cell_size.x, blueprint.cell_size.y);
}

ui::Rect target_screen_box(const Simulation &simulation, const SceneCamera &eye, DisruptionKind kind,
                           std::size_t target) {
    switch (kind) {
    case DisruptionKind::mover_failure:
        return mover_box(simulation, eye, target);
    case DisruptionKind::producer_stop:
        return solid_box(eye, producer_footprint(simulation, target),
                         solid_height(simulation.blueprint(), solid_share::producer));
    case DisruptionKind::aisle_block:
        return solid_box(eye, simulation.floor_plan().aisle_bounds(int(target)), 0);
    case DisruptionKind::rush_order: {
        const auto &movers = simulation.fleet().movers;
        const auto carrier = std::ranges::find(movers, std::optional<std::uint64_t>(target), &Mover::product);
        if (carrier == movers.end())
            return {};
        return mover_box(simulation, eye, std::size_t(carrier - movers.begin()));
    }
    }
    return {};
}

ui::Rect target_screen_box(const Simulation &simulation, const kinetra::Camera2D &camera, DisruptionKind kind,
                           std::size_t target) {
    return target_screen_box(simulation, SceneCamera{camera}, kind, target);
}

std::optional<PickedTarget> picked_target(const Simulation &simulation, const SceneCamera &eye, Vec2 at,
                                          float minimum_pixels) {
    const auto &movers = simulation.fleet().movers;
    const auto &producers = simulation.production().producers();
    struct Candidate {
        PickedTarget target;
        float depth;
    };
    std::vector<Candidate> candidates;
    candidates.reserve(movers.size() + producers.size());
    for (std::size_t i = 0; i < movers.size(); ++i)
        candidates.push_back({{DisruptionKind::mover_failure, i}, floor_depth(eye, movers[i].body.position)});
    for (std::size_t i = 0; i < producers.size(); ++i)
        candidates.push_back(
            {{DisruptionKind::producer_stop, i}, floor_depth(eye, producers[i].definition.position)});
    std::ranges::stable_sort(candidates, {}, &Candidate::depth);
    std::vector<ui::Rect> boxes;
    boxes.reserve(candidates.size());
    for (const auto &candidate : candidates)
        boxes.push_back(target_screen_box(simulation, eye, candidate.target.kind, candidate.target.index));
    const auto hit = ui::touch_hit(boxes, at, minimum_pixels);
    if (!hit)
        return std::nullopt;
    return candidates[*hit].target;
}

Vec2 pointed_floor(const Simulation &simulation, const SceneCamera &eye, Vec2 at) {
    Vec2 pointed = kinetra::flip_y(eye.ground(at));
    if (eye.view().mode == kinetra::ViewMode::flat)
        return pointed;
    float nearest = floor_depth(eye, pointed);
    const auto stand_on = [&](Vec2 center, Aabb footprint, float share) {
        const float depth = floor_depth(eye, center);
        if (depth < nearest &&
            solid_box(eye, footprint, solid_height(simulation.blueprint(), share)).contains(at)) {
            pointed = center;
            nearest = depth;
        }
    };
    const auto &grid = simulation.floor_plan().grid();
    const Vec2 half_cell = simulation.blueprint().cell_size / 2;
    for (int cell = 0; cell < grid.width() * grid.height(); ++cell)
        if (grid.blocked(cell))
            stand_on(grid.center(cell), around(grid.center(cell), half_cell), solid_share::blocked_cell);
    const auto &producers = simulation.production().producers();
    for (std::size_t i = 0; i < producers.size(); ++i)
        stand_on(producers[i].definition.position, producer_footprint(simulation, i), solid_share::producer);
    return pointed;
}
}
