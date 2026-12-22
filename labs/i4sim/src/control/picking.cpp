#include "i4sim/control/picking.h"

#include <kinetra/simulation/math3.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

namespace i4sim {
namespace {
using kinetra::Aabb;
using kinetra::Body;
using kinetra::Motion;
using kinetra::SceneCamera;
using kinetra::Vec3;
namespace ui = kinetra::ui;

constexpr float thinnest_body = 0.0001f;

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

float producer_reach(const Simulation &simulation) {
    const auto cell = simulation.blueprint().cell_size;
    return std::max(cell.x, cell.y) / 2;
}

Aabb producer_footprint(const Simulation &simulation, std::size_t index) {
    const float half = producer_reach(simulation);
    return around(simulation.production().producers().at(index).definition.position, {half, half});
}

ui::Rect mover_box(const Simulation &simulation, const SceneCamera &eye, std::size_t index) {
    return solid_box(eye, bounds(simulation.fleet().movers.at(index).body),
                     solid_height(simulation.blueprint(), solid_share::mover));
}

struct Solid {
    Body footprint;
    float base, top;
    std::optional<PickedTarget> target;
};

std::vector<Solid> standing_solids(const Simulation &simulation) {
    const auto &blueprint = simulation.blueprint();
    const auto &grid = simulation.floor_plan().grid();
    const auto &producers = simulation.production().producers();
    const float block_top = solid_height(blueprint, solid_share::blocked_cell);
    std::vector<Solid> solids;
    for (int cell = 0; cell < grid.width() * grid.height(); ++cell)
        if (grid.blocked(cell))
            solids.push_back({kinetra::box_body(grid.center(cell), blueprint.cell_size / 2, Motion::fixed), 0,
                              block_top, std::nullopt});
    const std::size_t blocks = solids.size();
    const float reach = producer_reach(simulation);
    for (std::size_t i = 0; i < producers.size(); ++i) {
        const auto &definition = producers[i].definition;
        const PickedTarget target{DisruptionKind::producer_stop, i};
        for (auto &block : std::span(solids).first(blocks))
            if (grid.cell(block.footprint.position) == grid.cell(definition.position))
                block.target = target;
        solids.push_back({definition.rectangular
                              ? kinetra::box_body(definition.position, {reach, reach}, Motion::fixed)
                              : kinetra::circle_body(definition.position, reach, Motion::fixed),
                          block_top, solid_height(blueprint, solid_share::producer), target});
    }
    return solids;
}

std::optional<float> height_entering(const Body &footprint, Vec3 from, Vec3 to) {
    const auto over_floor = [](Vec3 point) { return kinetra::flip_y({point.x, point.y}); };
    const auto entered = kinetra::sweep_circle(
        kinetra::circle_body(over_floor(from), thinnest_body, Motion::controlled), over_floor(to), footprint);
    if (!entered)
        return std::nullopt;
    return kinetra::lerp(from, to, entered->fraction).z;
}

const Solid *seen_solid(std::span<const Solid> solids, const SceneCamera &eye, Vec2 at) {
    const Vec3 above = eye.ray(at).origin, below = kinetra::at_height(eye.ground(at), 0);
    const Solid *seen = nullptr;
    float highest = 0;
    for (const auto &solid : solids) {
        const auto entering = height_entering(solid.footprint, above, below);
        const auto leaving = height_entering(solid.footprint, below, above);
        if (!entering || !leaving)
            continue;
        const float met = std::min(*entering, solid.top);
        if (met >= solid.base && met >= *leaving && met > highest) {
            seen = &solid;
            highest = met;
        }
    }
    return seen;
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
    if (eye.view().mode != kinetra::ViewMode::flat) {
        auto solids = standing_solids(simulation);
        for (std::size_t i = 0; i < movers.size(); ++i)
            solids.push_back({movers[i].body, 0, solid_height(simulation.blueprint(), solid_share::mover),
                              PickedTarget{DisruptionKind::mover_failure, i}});
        if (const auto *seen = seen_solid(solids, eye, at); seen && seen->target)
            return seen->target;
        std::ranges::replace_if(
            boxes,
            [&](const ui::Rect &box) { return box.size.x >= minimum_pixels && box.size.y >= minimum_pixels; },
            ui::Rect{});
    }
    const auto hit = ui::touch_hit(boxes, at, minimum_pixels);
    if (!hit)
        return std::nullopt;
    return candidates[*hit].target;
}

Vec2 pointed_floor(const Simulation &simulation, const SceneCamera &eye, Vec2 at) {
    if (eye.view().mode != kinetra::ViewMode::flat) {
        const auto solids = standing_solids(simulation);
        if (const auto *seen = seen_solid(solids, eye, at))
            return seen->footprint.position;
    }
    return kinetra::flip_y(eye.ground(at));
}
}
