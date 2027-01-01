#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace i4sim::detail {
using namespace kinetra;
namespace {
constexpr float area_epsilons = 4;

bool wide_enough_for_areas(const Blueprint &blueprint) {
    const Vec2 smallest{rounding_guard(area_epsilons, blueprint.dimension.x),
                        rounding_guard(area_epsilons, blueprint.dimension.y)};
    return std::ranges::all_of(blueprint.movers, [&](const MoverDefinition &mover) {
        const Vec2 half = mover_spec(mover.model).dimension * blueprint.length_scale / 2;
        return half.x > smallest.x && half.y > smallest.y;
    });
}
}

FloorPlan::FloorPlan(const Blueprint &blueprint)
    : grid_(blueprint.dimension, blueprint.cell_size), closed_grid_(blueprint.dimension, blueprint.cell_size),
      areas_told_apart_(wide_enough_for_areas(blueprint)),
      zone_index_(std::max(blueprint.cell_size.x, blueprint.cell_size.y), kinetra::OversizedQuery::scanned),
      border_index_(std::max(blueprint.cell_size.x, blueprint.cell_size.y), kinetra::OversizedQuery::scanned),
      cell_size_(blueprint.cell_size), dimension_(blueprint.dimension),
      mover_max_extent_(blueprint.mover_max_extent), length_scale_(blueprint.length_scale) {
    presence_.assign(std::size_t(grid_.width()) * std::size_t(grid_.height()), 0);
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
        if (!grid_.blocked(grid_.cell(definition.position)))
            block_area(definition.position - Vec2{radius, radius}, {radius * 2, radius * 2});
    areas_ = GridAreas(grid_);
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
    closed_cells_.assign(std::size_t(grid_.width()) * std::size_t(grid_.height()), 0);
    processing_cells_.assign(std::size_t(grid_.width()) * std::size_t(grid_.height()), false);
    const Vec2 processing_size{mover_max_extent_, mover_max_extent_};
    for (const auto &definition : blueprint.producers) {
        const auto corner = definition.processing_position;
        processing_reservations_.push_back({corner, corner + processing_size});
        if (const int id = grid_.cell(processing_goal(corner)); id >= 0)
            processing_cells_[std::size_t(id)] = true;
    }
    find_places_behind_stations();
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

bool FloorPlan::aisle_origin(int cell) const {
    return cell >= 0 && cell < grid_.width() * grid_.height() && !grid_.blocked(cell);
}

std::vector<int> FloorPlan::aisle_cells(int origin) const {
    if (!aisle_origin(origin))
        throw std::out_of_range("No aisle at this cell");
    const int x = origin % grid_.width(), y = origin / grid_.width();
    const auto free = [this](int cx, int cy) {
        return cx >= 0 && cy >= 0 && cx < grid_.width() && cy < grid_.height() &&
               !grid_.blocked(cy * grid_.width() + cx);
    };
    const auto run = [&](int dx, int dy) {
        int length = 0;
        while (free(x + (length + 1) * dx, y + (length + 1) * dy))
            ++length;
        return length;
    };
    const int across = run(0, 1) + run(0, -1);
    const int along = run(1, 0) + run(-1, 0);
    const int dx = along >= across ? 1 : 0, dy = 1 - dx;
    std::vector<int> cells{origin};
    for (const int sign : {-1, 1})
        for (int k = 1; k <= aisle_reach && free(x + sign * k * dx, y + sign * k * dy); ++k)
            cells.push_back((y + sign * k * dy) * grid_.width() + x + sign * k * dx);
    std::ranges::sort(cells);
    return cells;
}

Aabb FloorPlan::aisle_bounds(int origin) const {
    const auto cells = aisle_cells(origin);
    Aabb box{grid_.center(cells.front()) - cell_size_ / 2, grid_.center(cells.front()) + cell_size_ / 2};
    for (const int cell : cells) {
        const Vec2 center = grid_.center(cell);
        box.min = {std::min(box.min.x, center.x - cell_size_.x / 2),
                   std::min(box.min.y, center.y - cell_size_.y / 2)};
        box.max = {std::max(box.max.x, center.x + cell_size_.x / 2),
                   std::max(box.max.y, center.y + cell_size_.y / 2)};
    }
    return box;
}

bool FloorPlan::aisle_closed(int origin) const {
    return std::ranges::any_of(closed_,
                               [origin](const ClosedAisle &aisle) { return aisle.origin == origin; });
}

void FloorPlan::mark_closed(int origin, bool closed) {
    if (closed) {
        auto cells = aisle_cells(origin);
        for (const int cell : cells) {
            ++closed_cells_[std::size_t(cell)];
            closed_grid_.block(cell);
        }
        closed_.push_back({origin, std::move(cells)});
        return;
    }
    const auto at = std::ranges::find(closed_, origin, &ClosedAisle::origin);
    for (const int cell : at->cells)
        if (--closed_cells_[std::size_t(cell)] == 0)
            closed_grid_.block(cell, false);
    closed_.erase(at);
}

void FloorPlan::close_aisle(int origin, bool closed) {
    if (!aisle_origin(origin))
        throw std::out_of_range("No aisle at this cell");
    if (aisle_closed(origin) == closed)
        return;
    std::vector<std::uint16_t> before = closed_cells_;
    mark_closed(origin, closed);
    std::vector<float> weights(closed_cells_.size());
    for (std::size_t id = 0; id < weights.size(); ++id) {
        weights[id] = grid_.weight(int(id));
        if (before[id] == 0 && closed_cells_[id] > 0)
            weights[id] += closed_weight;
        else if (before[id] > 0 && closed_cells_[id] == 0)
            weights[id] = std::max(0.f, weights[id] - closed_weight);
    }
    grid_.weights(weights);
}

void FloorPlan::restore_closed(std::span<const int> origins) {
    for (const auto &aisle : closed_)
        for (const int cell : aisle.cells)
            closed_grid_.block(cell, false);
    closed_.clear();
    std::ranges::fill(closed_cells_, std::uint16_t{0});
    for (const int origin : origins)
        mark_closed(origin, true);
}

std::vector<int> FloorPlan::closed_aisles() const {
    std::vector<int> origins;
    for (const auto &aisle : closed_)
        origins.push_back(aisle.origin);
    return origins;
}

bool FloorPlan::closed_cell(int cell) const {
    return cell >= 0 && std::size_t(cell) < closed_cells_.size() && closed_cells_[std::size_t(cell)] > 0;
}

std::vector<int> FloorPlan::closed_aisles_at(Vec2 position) const {
    std::vector<int> origins;
    const int cell = grid_.cell(position);
    if (!closed_cell(cell))
        return origins;
    for (const auto &aisle : closed_)
        if (std::ranges::find(aisle.cells, cell) != aisle.cells.end())
            origins.push_back(aisle.origin);
    return origins;
}

bool FloorPlan::closed_for(int cell, std::span<const int> allowed) const {
    if (!closed_cell(cell))
        return false;
    for (const auto &aisle : closed_)
        if (std::ranges::find(allowed, aisle.origin) == allowed.end() &&
            std::ranges::find(aisle.cells, cell) != aisle.cells.end())
            return true;
    return false;
}

bool FloorPlan::crosses_closed(Vec2 from, std::span<const Vec2> route, std::span<const int> allowed) const {
    if (closed_.empty())
        return false;
    std::optional<WeightedGrid> local;
    if (!allowed.empty()) {
        local = closed_grid_;
        for (int cell = 0; cell < grid_.width() * grid_.height(); ++cell)
            if (closed_cell(cell) && !closed_for(cell, allowed))
                local->block(cell, false);
    }
    const auto &closed = local ? *local : closed_grid_;
    for (const Vec2 to : route) {
        if (!closed.clear(from, to))
            return true;
        from = to;
    }
    return false;
}

std::vector<Vec2> FloorPlan::processing_goals() const {
    std::vector<Vec2> goals;
    for (const auto &reservation : processing_reservations_)
        goals.push_back(processing_goal(reservation.min));
    return goals;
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

void FloorPlan::find_places_behind_stations() {
    auto without_stations = grid_;
    for (std::size_t id = 0; id < processing_cells_.size(); ++id)
        if (processing_cells_[id])
            without_stations.block(int(id));
    const GridAreas parts(without_stations), whole(grid_);
    std::vector<int> cells(std::size_t(parts.count())), widest(std::size_t(whole.count()));
    const auto each_free = [&](const auto &use) {
        for (int id = 0; id < int(processing_cells_.size()); ++id)
            if (!without_stations.blocked(id))
                use(std::size_t(id), cells[std::size_t(parts.area(id))], widest[std::size_t(whole.area(id))]);
    };
    each_free([](std::size_t, int &part, int &) { ++part; });
    each_free([](std::size_t, int part, int &most) { most = std::max(most, part); });
    behind_stations_.assign(processing_cells_.size(), false);
    each_free([&](std::size_t id, int part, int most) { behind_stations_[id] = part < most; });
}

void FloorPlan::find_junctions() {
    auto open = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < grid_.width() && y < grid_.height() &&
               !grid_.blocked(y * grid_.width() + x);
    };
    auto degree = [&](int x, int y) {
        return int(open(x - 1, y)) + int(open(x + 1, y)) + int(open(x, y - 1)) + int(open(x, y + 1));
    };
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

float FloorPlan::same_point() const {
    return rounding_guard(same_point_epsilons, std::max(dimension_.x, dimension_.y));
}

void FloorPlan::update_heatmap(std::span<const Mover> movers, bool enabled, RouteTies ties) {
    const float rounding = ties == RouteTies::travel ? same_point() : 0;
    std::vector<float> weights(std::size_t(grid_.width() * grid_.height()));
    for (const auto &m : movers) {
        const Vec2 size = m.body.half_extents * 2;
        const float x = cell_size_.x / size.x, y = cell_size_.y / size.y;
        const float delta = (x < 2 && y < 2 ? 16.f : x < 2 || y < 2 ? 8.f : 4.f) / 4;
        const Vec2 half = m.body.half_extents - Vec2{rounding, rounding};
        for (Vec2 corner :
             {m.body.position - half, m.body.position + half, m.body.position + Vec2{-half.x, half.y},
              m.body.position + Vec2{half.x, -half.y}}) {
            const int id = grid_.cell(corner);
            if (id >= 0)
                weights[std::size_t(id)] += delta;
        }
    }
    if (!enabled)
        std::fill(weights.begin(), weights.end(), 0.f);
    for (std::size_t id = 0; id < weights.size(); ++id)
        if (closed_cells_[id] > 0)
            weights[id] += closed_weight;
    grid_.weights(weights);
}

void FloorPlan::count_presence(std::span<const Mover> movers) {
    for (const auto &m : movers) {
        const int id = grid_.cell(m.body.position);
        if (id >= 0)
            ++presence_[std::size_t(id)];
    }
}
}
