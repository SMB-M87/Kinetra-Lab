#include "i4sim/control/picking.h"

#include <kinetra/view/solid_height.h>
#include <kinetra/view/solid_picker.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <cstdint>
#include <map>
#include <vector>

namespace i4sim {
namespace {
using kinetra::Aabb;
using kinetra::flip_y;
using kinetra::SceneCamera;
using kinetra::SolidHeight;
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
    const float across = camera.world_to_screen(flip_y(footprint.center())).x;
    return {{across, camera.viewport.y}, {}};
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

class StandingSolids {
  public:
    struct Solid {
        Vec2 floor;
        std::optional<PickedTarget> target;
    };

    void box(Vec2 center, Vec2 half, SolidHeight rise, std::optional<PickedTarget> target = {}) {
        drawn_.box(flip_y(center), half, 0, rise);
        solids_.push_back({center, target});
    }
    void circle(Vec2 center, float radius, SolidHeight rise, std::optional<PickedTarget> target = {}) {
        drawn_.circle(flip_y(center), radius, rise);
        solids_.push_back({center, target});
    }
    void line(Vec2 from, Vec2 to, float width, SolidHeight rise, Vec2 floor) {
        drawn_.line(flip_y(from), flip_y(to), width, rise);
        solids_.push_back({floor, std::nullopt});
    }
    std::optional<Solid> nearest(const SceneCamera &eye, Vec2 at) const {
        if (const auto seen = drawn_.nearest(eye, at))
            return solids_[*seen];
        return std::nullopt;
    }

  private:
    kinetra::SolidPicker drawn_;
    std::vector<Solid> solids_;
};

StandingSolids standing_solids(const Simulation &simulation, const SceneCamera &eye) {
    const auto &blueprint = simulation.blueprint();
    const auto &plan = simulation.floor_plan();
    const auto &grid = plan.grid();
    const auto &producers = simulation.production().producers();
    const float block_top = solid_height(blueprint, solid_share::blocked_cell);
    const float reach = producer_reach(simulation);
    StandingSolids solids;
    std::map<int, PickedTarget> carried;
    for (std::size_t i = 0; i < producers.size(); ++i) {
        const auto &definition = producers[i].definition;
        const PickedTarget target{DisruptionKind::producer_stop, i};
        const SolidHeight rise{block_top, solid_height(blueprint, solid_share::producer) - block_top};
        carried.insert_or_assign(grid.cell(definition.position), target);
        if (definition.rectangular)
            solids.box(definition.position, {reach, reach}, rise, target);
        else
            solids.circle(definition.position, reach, rise, target);
    }
    for (int cell = 0; cell < grid.width() * grid.height(); ++cell)
        if (grid.blocked(cell)) {
            const auto producer = carried.find(cell);
            solids.box(grid.center(cell), blueprint.cell_size / 2, {0, block_top},
                       producer == carried.end() ? std::nullopt : std::optional{producer->second});
        }
    const float width = eye.camera().world_length(barrier_pixels);
    for (const int origin : plan.closed_aisles())
        for (const auto &[from, to] : aisle_barriers(plan, origin))
            solids.line(from, to, width, {0, solid_height(blueprint, solid_share::barrier)},
                        grid.center(origin));
    return solids;
}
}

std::array<Barrier, 2> aisle_barriers(const detail::FloorPlan &floor, int origin) {
    const auto [low, high] = floor.aisle_bounds(origin);
    if (high.x - low.x >= high.y - low.y)
        return {Barrier{low, {low.x, high.y}}, Barrier{{high.x, low.y}, high}};
    return {Barrier{low, {high.x, low.y}}, Barrier{{low.x, high.y}, high}};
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
    case DisruptionKind::aisle_block: {
        const auto &plan = simulation.floor_plan();
        const float barrier =
            plan.aisle_closed(int(target)) ? solid_height(simulation.blueprint(), solid_share::barrier) : 0;
        return solid_box(eye, plan.aisle_bounds(int(target)), barrier);
    }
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
    std::vector<PickedTarget> targets;
    targets.reserve(movers.size() + producers.size());
    for (std::size_t i = 0; i < movers.size(); ++i)
        targets.push_back({DisruptionKind::mover_failure, i});
    for (std::size_t i = 0; i < producers.size(); ++i)
        targets.push_back({DisruptionKind::producer_stop, i});
    std::vector<ui::Rect> boxes;
    boxes.reserve(targets.size());
    for (const auto &target : targets)
        boxes.push_back(target_screen_box(simulation, eye, target.kind, target.index));
    if (eye.view().mode != kinetra::ViewMode::flat) {
        auto solids = standing_solids(simulation, eye);
        for (std::size_t i = 0; i < movers.size(); ++i)
            solids.box(movers[i].body.position, movers[i].body.half_extents,
                       {0, solid_height(simulation.blueprint(), solid_share::mover)},
                       PickedTarget{DisruptionKind::mover_failure, i});
        if (const auto seen = solids.nearest(eye, at); seen && seen->target)
            return seen->target;
        std::ranges::replace_if(
            boxes,
            [&](const ui::Rect &box) { return box.size.x >= minimum_pixels && box.size.y >= minimum_pixels; },
            ui::Rect{});
    }
    const auto hit = ui::touch_hit(boxes, at, minimum_pixels);
    if (!hit)
        return std::nullopt;
    return targets[*hit];
}

Vec2 pointed_floor(const Simulation &simulation, const SceneCamera &eye, Vec2 at) {
    if (eye.view().mode != kinetra::ViewMode::flat)
        if (const auto seen = standing_solids(simulation, eye).nearest(eye, at))
            return seen->floor;
    return flip_y(eye.ground(at));
}
}
