#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace i4sim::detail {
using namespace kinetra;

FloorPlan::FloorPlan(const Blueprint &blueprint)
    : grid_(blueprint.dimension, blueprint.cell_size),
      zone_index_(std::max(blueprint.cell_size.x, blueprint.cell_size.y)),
      border_index_(std::max(blueprint.cell_size.x, blueprint.cell_size.y)), cell_size_(blueprint.cell_size),
      dimension_(blueprint.dimension), mover_max_extent_(blueprint.mover_max_extent),
      length_scale_(blueprint.length_scale) {
    auto block_area = [&](Vec2 p, Vec2 size) {
        for (float y = p.y; y < p.y + size.y; y += cell_size_.y)
            for (float x = p.x; x < p.x + size.x; x += cell_size_.x) {
                const int id = grid_.cell(Vec2{x, y} + cell_size_ / 2);
                if (id >= 0)
                    grid_.block(id);
            }
    };
    for (const auto &z : blueprint.zones)
        block_area(z.position, z.dimension);
    const float radius = std::max(cell_size_.x, cell_size_.y) / 2;
    for (const auto &definition : blueprint.producers)
        // A producer already in a forbidden cell does not add another footprint.
        if (!grid_.blocked(grid_.cell(definition.position)))
            block_area(definition.position - Vec2{radius, radius}, {radius * 2, radius * 2});
    borders_ = grid_.borders();
    border_boxes_.reserve(borders_.size());
    border_walls_.reserve(borders_.size());
    for (const auto &edge : borders_) {
        border_boxes_.push_back({{std::min(edge.start.x, edge.end.x), std::min(edge.start.y, edge.end.y)},
                                 {std::max(edge.start.x, edge.end.x), std::max(edge.start.y, edge.end.y)}});
        auto &wall = border_walls_.emplace_back();
        wall.shape = Shape::box;
        wall.motion = Motion::fixed;
        wall.position = (edge.start + edge.end) / 2;
        // A border of no width becomes a wall 0.001 mm thick on each side, the skin that the
        // contact resolver discounts: a model threshold, in millimeters in every tolerance mode.
        const float thinnest = 0.001f * length_scale_;
        wall.half_extents = {std::max(thinnest, std::abs(edge.end.x - edge.start.x) / 2),
                             std::max(thinnest, std::abs(edge.end.y - edge.start.y) / 2)};
    }
    border_index_.rebuild(border_boxes_);
    find_junctions();
    junction_count_ = zones_.size();
    find_corridors();
    std::vector<Aabb> boxes;
    for (const auto &zone : zones_) {
        const auto extent = zone.half_extents + clearance();
        boxes.push_back({zone.center - extent, zone.center + extent});
    }
    zone_index_.rebuild(boxes);
    processing_cells_.assign(std::size_t(grid_.width()) * std::size_t(grid_.height()), false);
    const Vec2 processing_size{mover_max_extent_, mover_max_extent_};
    for (const auto &definition : blueprint.producers) {
        const auto corner = definition.processing_position;
        processing_reservations_.push_back({corner, corner + processing_size});
        if (const int id = grid_.cell(processing_goal(corner)); id >= 0)
            processing_cells_[std::size_t(id)] = true;
    }
}

Vec2 FloorPlan::junction_center(std::size_t index) const {
    if (index >= junction_count_)
        throw std::out_of_range("Junction index");
    return zones_[index].center;
}

Aabb FloorPlan::corridor_bounds(std::size_t index) const {
    if (index >= corridor_count())
        throw std::out_of_range("Corridor index");
    const auto &zone = zones_[junction_count_ + index];
    return {zone.center - zone.half_extents, zone.center + zone.half_extents};
}

bool FloorPlan::processing_clear(Aabb footprint) const {
    return std::none_of(processing_reservations_.begin(), processing_reservations_.end(),
                        [footprint](Aabb reservation) { return footprint.overlaps(reservation); });
}

bool FloorPlan::passage_cell(int id) const {
    if (grid_.blocked(id))
        return false;
    const int x = id % grid_.width(), y = id / grid_.width();
    const auto closed = [&](int cx, int cy) {
        return cx < 0 || cy < 0 || cx >= grid_.width() || cy >= grid_.height() ||
               grid_.blocked(cy * grid_.width() + cx);
    };
    return (closed(x - 1, y) && closed(x + 1, y)) || (closed(x, y - 1) && closed(x, y + 1));
}

void FloorPlan::find_junctions() {
    auto open = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < grid_.width() && y < grid_.height() &&
               !grid_.blocked(y * grid_.width() + x);
    };
    auto degree = [&](int x, int y) {
        return int(open(x - 1, y)) + int(open(x + 1, y)) + int(open(x, y - 1)) + int(open(x, y + 1));
    };
    // Only isolated T/+ junctions with one-cell corridor arms. Adjacent junctions
    // and open factory floors need a richer zone/exit reservation policy.
    for (int y = 0; y < grid_.height(); ++y)
        for (int x = 0; x < grid_.width(); ++x) {
            if (!open(x, y) || degree(x, y) < 3)
                continue;
            bool corridors = true;
            for (auto delta : {Vec2{-1, 0}, Vec2{1, 0}, Vec2{0, -1}, Vec2{0, 1}}) {
                const int nx = x + int(delta.x), ny = y + int(delta.y);
                if (open(nx, ny) && degree(nx, ny) != 2)
                    corridors = false;
            }
            if (corridors)
                zones_.push_back({grid_.center(y * grid_.width() + x), cell_size_ / 2, false, false});
        }
}

void FloorPlan::find_corridors() {
    auto open = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < grid_.width() && y < grid_.height() &&
               !grid_.blocked(y * grid_.width() + x);
    };
    // Straight one-cell corridors are exclusive zones only when both ends open
    // into a two-cell-deep, three-cell-wide room. Dead ends and bends are excluded.
    for (bool vertical : {false, true}) {
        const int along_limit = vertical ? grid_.height() : grid_.width();
        const int across_limit = vertical ? grid_.width() : grid_.height();
        auto free = [&](int along, int across) {
            return vertical ? open(across, along) : open(along, across);
        };
        auto narrow = [&](int along, int across) {
            return free(along, across) && free(along - 1, across) && free(along + 1, across) &&
                   !free(along, across - 1) && !free(along, across + 1);
        };
        auto room = [&](int mouth, int direction, int across) {
            for (int depth = 0; depth < 2; ++depth)
                for (int side = -1; side <= 1; ++side)
                    if (!free(mouth + depth * direction, across + side))
                        return false;
            return true;
        };
        for (int across = 0; across < across_limit; ++across)
            for (int along = 0; along < along_limit; ++along) {
                if (!narrow(along, across) || narrow(along - 1, across))
                    continue;
                const int first = along;
                while (along + 1 < along_limit && narrow(along + 1, across))
                    ++along;
                const int last = along;
                // Bound zone indexing work for unusually large custom layouts.
                if (last - first + 1 > 256 || !room(first - 1, -1, across) || !room(last + 1, 1, across))
                    continue;
                const Vec2 cell_start =
                    vertical ? Vec2{float(across), float(first)} : Vec2{float(first), float(across)};
                const Vec2 cells =
                    vertical ? Vec2{1, float(last - first + 1)} : Vec2{float(last - first + 1), 1};
                const Vec2 size{cells.x * cell_size_.x, cells.y * cell_size_.y};
                const Vec2 low{cell_start.x * cell_size_.x, cell_start.y * cell_size_.y};
                zones_.push_back({low + size / 2, size / 2, true, vertical});
            }
    }
}

void FloorPlan::update_heatmap(std::span<const Mover> movers, bool enabled) {
    std::vector<float> weights(std::size_t(grid_.width() * grid_.height()));
    for (const auto &m : movers) {
        const Vec2 size = m.body.half_extents * 2;
        const float x = cell_size_.x / size.x, y = cell_size_.y / size.y;
        const float delta = (x < 2 && y < 2 ? 16.f : x < 2 || y < 2 ? 8.f : 4.f) / 4;
        for (Vec2 corner : {m.body.position - m.body.half_extents, m.body.position + m.body.half_extents,
                            m.body.position + Vec2{-m.body.half_extents.x, m.body.half_extents.y},
                            m.body.position + Vec2{m.body.half_extents.x, -m.body.half_extents.y}}) {
            const int id = grid_.cell(corner);
            if (id >= 0)
                weights[std::size_t(id)] += delta;
        }
    }
    if (!enabled)
        std::fill(weights.begin(), weights.end(), 0.f);
    grid_.weights(weights);
}
} // namespace i4sim::detail
